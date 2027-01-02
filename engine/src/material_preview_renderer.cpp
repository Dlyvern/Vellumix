#include "engine/material_preview_renderer.hpp"

#include "engine/primitives.hpp"
#include "engine/upload.hpp"

#include "assets/mesh_optimizer.hpp"
#include "assets/mesh_packer.hpp"
#include "draw_list.hpp"
#include "scene_gpu_data.hpp"
#include "sun_projection.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/gpu/shader_file.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <span>
#include <utility>
#include <vector>

namespace vlx::engine
{
    namespace
    {
        constexpr gpu::Format k_colorFormat = gpu::Format::RGBA16Sfloat;
        constexpr gpu::Format k_depthFormat = gpu::Format::D32Sfloat;
        constexpr gpu::Format k_pictureFormat = gpu::Format::RGBA8Srgb;
        constexpr gpu::Extent2D k_surroundingsSize{196, 130};
        constexpr uint32_t k_shadowResolution = 1024;
        constexpr uint32_t k_samplesPerSide = 2;
        constexpr float k_ballRadius = 0.5f;
        constexpr float k_lampIlluminance = 1500.0f;

        struct FloorPush
        {
            math::Vec3 right{0.0f};
            float texelX{0.0f};
            math::Vec3 up{0.0f};
            float texelY{0.0f};
            uint64_t scene{0};
            uint32_t tiled{0};
        };

        static_assert(offsetof(FloorPush, up) == 16 && offsetof(FloorPush, scene) == 32 && offsetof(FloorPush, tiled) == 40, "FloorPush must match the push block of preview_floor.frag");

        struct SurroundingsPush
        {
            math::Vec3 lightDirection{0.0f};
            float sunIlluminance{0.0f};
        };

        struct PicturePush
        {
            uint32_t colorTexture{0};
            uint32_t curve{0};
        };

        uint64_t writeFrameBytes(gpu::CommandList& commands, std::span<const std::byte> bytes)
        {
            const gpu::FrameMemory memory = commands.allocateFrameMemory(bytes.size(), 16);

            if(!memory.valid())
                return 0;

            std::memcpy(memory.data, bytes.data(), bytes.size());
            return memory.deviceAddress;
        }

        template<typename T>
        uint64_t writeFrameData(gpu::CommandList& commands, const T& data)
        {
            return writeFrameBytes(commands, std::as_bytes(std::span(&data, 1)));
        }

        const gpu::GraphicsPipelineDesc& findPipeline(const MeshPipelines& pipelines, const Material& material)
        {
            return pipelines.get(material.alphaMode == assets::AlphaMode::Mask, material.subsurface > 0.0f, false, false);
        }

        bool isTranslucent(const Material& material)
        {
            return material.alphaMode == assets::AlphaMode::Translucent;
        }

        bool isDecal(const Material& material)
        {
            return material.alphaMode == assets::AlphaMode::Decal;
        }

        uint32_t findShapeTexture(std::span<const BoxValueGpuData> boxValues)
        {
            const auto found = std::ranges::find_if(boxValues, [](const BoxValueGpuData& value) { return value.texture != k_noTexture; });
            return found != boxValues.end() ? found->texture : k_noTexture;
        }
    } //namespace

    struct MaterialPreviewRenderer::BallPush
    {
        MeshPushConstants mesh;
        uint32_t drawOrder{0};
        uint32_t scatterTexture{k_noTexture};
        uint32_t pictureTexture{k_noTexture};
        uint32_t surfaceTexture{k_noTexture};
        uint32_t nearestTexture{k_noTexture};
        float closenessScale{0.0f};
    };

    std::unique_ptr<MaterialPreviewRenderer> MaterialPreviewRenderer::create(gpu::Device& device)
    {
        auto renderer = std::unique_ptr<MaterialPreviewRenderer>(new MaterialPreviewRenderer(device));

        if(!renderer->loadPipelines() || !renderer->loadBall() || !renderer->createTargets())
        {
            VLX_ERROR("The material preview could not be started");
            return nullptr;
        }

        renderer->preparePipelines();
        return renderer;
    }

    MaterialPreviewRenderer::MaterialPreviewRenderer(gpu::Device& device) : m_device(device)
    {
        static_assert(offsetof(BallPush, drawOrder) == 104 && offsetof(BallPush, pictureTexture) == 112 && sizeof(BallPush) == 128, "BallPush must match the push block of static_mesh.glsl");
    }

    MaterialPreviewRenderer::~MaterialPreviewRenderer() = default;

    bool MaterialPreviewRenderer::loadPipelines()
    {
        m_shadowPipelines = std::make_unique<MeshPipelines>();
        m_shadowPipelines->opaque = makeMeshPipeline();
        m_shadowPipelines->opaque.depthFormat = k_depthFormat;
        m_shadowPipelines->masked = m_shadowPipelines->opaque;
        m_shadowPipelines->masked.fragmentShader = gpu::loadShader("shadow_masked.frag");

        gpu::GraphicsPipelineDesc mesh = makeMeshPipeline();
        mesh.fragmentShader = gpu::loadShader("preview_material.frag");
        mesh.colorFormat = k_colorFormat;
        mesh.depthFormat = k_depthFormat;

        const auto withConstants = [&mesh](std::vector<gpu::SpecializationConstant> constants)
        {
            gpu::GraphicsPipelineDesc pipeline = mesh;
            pipeline.constants = std::move(constants);
            return pipeline;
        };

        m_meshPipelines = std::make_unique<MeshPipelines>();
        m_meshPipelines->opaque = mesh;
        m_meshPipelines->masked = withConstants({{k_alphaMaskConstant, 1}});
        m_meshPipelines->subsurface = withConstants({{k_subsurfaceConstant, 1}});
        m_meshPipelines->maskedSubsurface = withConstants({{k_alphaMaskConstant, 1}, {k_subsurfaceConstant, 1}});
        m_translucentPipeline = withConstants({{k_translucentConstant, 1}});
        m_decalPipeline = withConstants({{k_decalConstant, 1}});

        const auto makeFullscreen = [](const char* shader, gpu::Format format)
        {
            gpu::GraphicsPipelineDesc pipeline;
            pipeline.vertexShader = gpu::loadShader("fullscreen.vert");
            pipeline.fragmentShader = gpu::loadShader(shader);
            pipeline.colorFormat = format;
            pipeline.depthTest = false;
            pipeline.depthWrite = false;
            return pipeline;
        };

        m_floorPipeline = makeFullscreen("preview_floor.frag", k_colorFormat);
        m_floorPipeline.depthFormat = k_depthFormat;
        m_surroundingsPipeline = makeFullscreen("preview_surroundings.frag", k_colorFormat);
        m_picturePipeline = makeFullscreen("preview_picture.frag", k_pictureFormat);

        const bool hasMesh = !mesh.vertexShader.empty() && !mesh.fragmentShader.empty() && !m_shadowPipelines->masked.fragmentShader.empty();
        return hasMesh && !m_floorPipeline.vertexShader.empty() && !m_floorPipeline.fragmentShader.empty() && !m_surroundingsPipeline.fragmentShader.empty() && !m_picturePipeline.fragmentShader.empty();
    }

    void MaterialPreviewRenderer::preparePipelines()
    {
        for(const gpu::GraphicsPipelineDesc* pipeline : {&m_surroundingsPipeline, &m_floorPipeline, &m_picturePipeline, &m_translucentPipeline, &m_decalPipeline, &m_shadowPipelines->opaque, &m_shadowPipelines->masked})
            m_device.preparePipeline(*pipeline);

        for(const gpu::GraphicsPipelineDesc* pipeline : {&m_meshPipelines->opaque, &m_meshPipelines->masked, &m_meshPipelines->subsurface, &m_meshPipelines->maskedSubsurface})
            m_device.preparePipeline(*pipeline);
    }

    bool MaterialPreviewRenderer::prepareBallPipeline(const Material& material, const MaterialProgram* program)
    {
        const gpu::GraphicsPipelineDesc ball = makeBallPipeline(material, program);
        const gpu::GraphicsPipelineDesc shadow = makeShadowPipeline(material, program);
        m_device.preparePipeline(ball, gpu::PipelinePriority::High);
        m_device.preparePipeline(shadow, gpu::PipelinePriority::High);
        return m_device.isPipelineReady(ball) && m_device.isPipelineReady(shadow);
    }

    bool MaterialPreviewRenderer::loadBall()
    {
        constexpr uint32_t k_segments = 128;
        constexpr uint32_t k_rings = 64;
        constexpr float k_textureRepeats = 2.0f;

        assets::MeshData data = Primitives::sphere(k_ballRadius, k_segments, k_rings);

        for(assets::MeshVertex& vertex : data.vertices)
            vertex.uv.x *= k_textureRepeats;

        assets::MeshPacker packer(data);
        packer.snapPositions();
        assets::MeshOptimizer(data).reorder();

        const assets::PackedMesh packed = packer.pack();
        const GeometrySize size = GeometrySize::of(packed);
        const std::shared_ptr<GeometryBuffer> geometry = GeometryBuffer::create(m_device, size);

        if(!geometry)
            return false;

        std::optional<GeometryRange> range = geometry->allocate(size);
        return range && uploadMesh(geometry, std::move(*range), packed, {}, m_ball);
    }

    bool MaterialPreviewRenderer::createTargets()
    {
        m_shadowMap = gpu::Texture::create(m_device, {.format = k_depthFormat, .extent = {k_shadowResolution, k_shadowResolution}, .usage = gpu::TextureUsage::SampledDepthTarget});
        m_surroundings = gpu::Texture::create(m_device, {.format = k_colorFormat, .extent = k_surroundingsSize, .usage = gpu::TextureUsage::ColorTarget});
        return m_shadowMap && m_surroundings;
    }

    bool MaterialPreviewRenderer::resize(gpu::Extent2D pictureSize)
    {
        if(m_color && m_depth && pictureSize.width == m_pictureSize.width && pictureSize.height == m_pictureSize.height)
            return true;

        const gpu::Extent2D extent{pictureSize.width * k_samplesPerSide, pictureSize.height * k_samplesPerSide};

        m_color = gpu::Texture::create(m_device, {.format = k_colorFormat, .extent = extent, .usage = gpu::TextureUsage::ColorTarget});
        m_depth = gpu::Texture::create(m_device, {.format = k_depthFormat, .extent = extent, .usage = gpu::TextureUsage::DepthTarget});
        m_farWall.reset();
        m_pictureSize = pictureSize;
        return m_color && m_depth;
    }

    void MaterialPreviewRenderer::render(gpu::CommandList& commands, MaterialPreview& preview)
    {
        constexpr float k_shadowMargin = 1.04f;

        const gpu::Extent2D size = preview.m_size;

        if(!preview.m_isOutdated || preview.m_model.materials.empty() || size.width == 0 || size.height == 0)
            return;

        const Material& material = *preview.m_assets.get(preview.m_model.materials.front());
        const bool keepsPicture = preview.m_picture && preview.m_pictureSize.width == size.width && preview.m_pictureSize.height == size.height;

        const bool canWait = keepsPicture || preview.m_look.ballOnly;

        if(!prepareBallPipeline(material, preview.m_program.get()) && canWait)
            return;

        preview.m_isOutdated = false;
        std::unique_ptr<gpu::Texture> picture = keepsPicture ? std::move(preview.m_picture) : gpu::Texture::create(m_device, {.format = k_pictureFormat, .extent = size, .usage = gpu::TextureUsage::ColorTarget});

        if(!picture || !resize(size))
            return;

        const PreviewLook& look = preview.m_look;
        const math::Vec3 lightDirection = look.light.getDirection();
        const math::Mat4 lightMatrix = makeSunMatrix({0.0f, k_ballRadius, 0.0f}, k_ballRadius * k_shadowMargin, lightDirection, k_shadowResolution, 0.0f);
        const View view = makeView(size, look.ballOnly);

        const math::Mat4 turn = math::toMat4(math::angleAxis(-0.5f * math::k_pi, {0.0f, 1.0f, 0.0f}));

        ObjectGpuData object;
        object.model = math::translate(math::Mat4(1.0f), {0.0f, k_ballRadius, 0.0f}) * turn;
        object.normalX = math::Vec3(turn[0]);
        object.normalY = math::Vec3(turn[1]);
        object.normalZ = math::Vec3(turn[2]);
        object.grid = m_ball.grid;

        const std::vector<BoxValueGpuData> boxValues = BoxValueGpuData::make(material, preview.m_assets);
        const MaterialProgram* program = preview.m_program.get();

        if(program && program->valueCount != boxValues.size())
        {
            VLX_ERROR("The preview has {} box values, but its shader reads {}", boxValues.size(), program->valueCount);
            program = nullptr;
        }

        const uint64_t boxValuesAddress = boxValues.empty() ? 0 : writeFrameBytes(commands, std::as_bytes(std::span(boxValues)));

        MaterialGpuData materialData = MaterialGpuData::make(material, preview.m_assets, look.emissiveStrength);

        if(program && isDecal(material))
            materialData.baseColorTexture = findShapeTexture(boxValues);

        BallPush push;
        MeshPushConstants& mesh = push.mesh;
        mesh.objects = writeFrameData(commands, object);
        mesh.materials = writeFrameData(commands, materialData);
        mesh.instances = writeFrameData(commands, InstanceGpuData{});
        mesh.scene = writeScene(commands, view, look.light, lightMatrix, boxValuesAddress, preview.m_clock.getTime());
        mesh.viewProjection = lightMatrix;

        const bool hasBoxValues = boxValues.empty() || boxValuesAddress != 0;
        const bool hasData = hasBoxValues && mesh.objects != 0 && mesh.materials != 0 && mesh.instances != 0 && mesh.scene != 0;
        bool isDrawn = hasData && drawSurroundings(commands, look.light) && drawShadow(commands, material, makeShadowPipeline(material, program), push);

        mesh.viewProjection = view.viewProjection;

        const gpu::GraphicsPipelineDesc pipeline = makeBallPipeline(material, program);

        if(isDrawn && isTranslucent(material) && material.doubleSided)
        {
            isDrawn = drawFarWall(commands, pipeline, push);
            push.pictureTexture = isDrawn ? m_farWall->getIndex() : k_noTexture;
        }

        isDrawn = isDrawn && drawScene(commands, view, look, material, pipeline, push) && drawPicture(commands, *picture, look.curve);

        preview.m_isOutdated = !hasData;

        if(!isDrawn && !keepsPicture)
            return;

        preview.m_picture = std::move(picture);
        preview.m_pictureSize = size;
    }

    MaterialPreviewRenderer::View MaterialPreviewRenderer::makeView(gpu::Extent2D size, bool ballOnly)
    {
        constexpr float k_fieldOfView = 30.0f;
        constexpr float k_distance = 3.1f;
        constexpr float k_ballOnlyDistance = 2.13f;
        constexpr float k_height = 13.0f;
        constexpr float k_targetHeight = 0.45f;

        const math::Vec3 target(0.0f, ballOnly ? k_ballRadius : k_targetHeight, 0.0f);
        const float distance = ballOnly ? k_ballOnlyDistance : k_distance;
        const float aspect = static_cast<float>(size.width) / static_cast<float>(size.height);
        const float halfHeight = std::tan(math::radians(k_fieldOfView) * 0.5f) / std::min(aspect, 1.0f);
        const float height = math::radians(k_height);

        View view;
        view.position = target + math::Vec3(0.0f, std::sin(height), std::cos(height)) * distance;
        view.forward = math::normalize(target - view.position);

        const math::Vec3 right = math::normalize(math::cross(view.forward, {0.0f, 1.0f, 0.0f}));
        view.right = right * (halfHeight * aspect);
        view.up = math::cross(right, view.forward) * halfHeight;
        view.viewProjection = math::perspective(2.0f * std::atan(halfHeight), aspect, 0.1f, 20.0f) * math::lookAt(view.position, target, {0.0f, 1.0f, 0.0f});
        return view;
    }

    uint64_t MaterialPreviewRenderer::writeScene(gpu::CommandList& commands, const View& view, const PreviewLight& light, const math::Mat4& lightMatrix, uint64_t boxValues, float materialTime) const
    {
        constexpr float k_exposure = 1.0f / 670.0f;
        constexpr float k_lampTangent = 0.06f;

        ShadowGpuData shadows;
        shadows.wideSunTexture = m_shadowMap->getIndex();
        shadows.wideSunMatrix = lightMatrix;
        shadows.sunTangent = k_lampTangent;

        SceneGpuData scene;
        scene.sunDirection = light.getDirection();
        scene.exposure = k_exposure;
        scene.sunIlluminance = math::Vec3(k_lampIlluminance * light.strength);
        scene.cameraPosition = view.position;
        scene.cameraForward = view.forward;
        scene.skyScale = math::Vec3(1.0f);
        scene.iblTexture = m_surroundings->getIndex();
        scene.shadows = writeFrameData(commands, shadows);
        scene.probes = writeFrameData(commands, ProbeGpuData{});
        scene.boxValues = boxValues;
        scene.materialTime = materialTime;

        return scene.shadows != 0 && scene.probes != 0 ? writeFrameData(commands, scene) : 0;
    }

    bool MaterialPreviewRenderer::drawSurroundings(gpu::CommandList& commands, const PreviewLight& light)
    {
        if(light == m_surroundingsLight)
            return true;

        if(!commands.beginRendering(m_surroundings->getHandle(), gpu::ClearColor{}))
            return false;

        const SurroundingsPush push{light.getDirection(), k_lampIlluminance * light.strength};
        drawFullscreen(commands, m_surroundingsPipeline, &push, sizeof(push));
        commands.endRendering();
        commands.transition(m_surroundings->getHandle(), gpu::TextureState::Sampled);

        m_surroundingsLight = light;
        return true;
    }

    gpu::GraphicsPipelineDesc MaterialPreviewRenderer::makeBallPipeline(const Material& material, const MaterialProgram* program) const
    {
        gpu::GraphicsPipelineDesc pipeline = findPipeline(*m_meshPipelines, material);

        if(isTranslucent(material))
            pipeline = m_translucentPipeline;
        else if(isDecal(material))
            pipeline = m_decalPipeline;

        if(program)
            pipeline.fragmentShader = program->preview;

        return pipeline;
    }

    gpu::GraphicsPipelineDesc MaterialPreviewRenderer::makeShadowPipeline(const Material& material, const MaterialProgram* program) const
    {
        gpu::GraphicsPipelineDesc pipeline = findPipeline(*m_shadowPipelines, material);

        if(program && !program->cutOut.empty() && !pipeline.fragmentShader.empty())
            pipeline.fragmentShader = program->cutOut;

        return pipeline;
    }

    bool MaterialPreviewRenderer::drawShadow(gpu::CommandList& commands, const Material& material, const gpu::GraphicsPipelineDesc& pipeline, const BallPush& push) const
    {
        if(!commands.beginRendering(std::span<const gpu::ColorAttachment>{}, {.texture = m_shadowMap->getHandle(), .store = true}))
            return false;

        if(!isTranslucent(material))
            drawBall(commands, pipeline, material.doubleSided ? gpu::CullMode::None : gpu::CullMode::Back, push);

        commands.endRendering();
        commands.transition(m_shadowMap->getHandle(), gpu::TextureState::Sampled);
        return true;
    }

    bool MaterialPreviewRenderer::drawFarWall(gpu::CommandList& commands, const gpu::GraphicsPipelineDesc& pipeline, const BallPush& push)
    {
        if(!m_farWall)
            m_farWall = gpu::Texture::create(m_device, {.format = k_colorFormat, .extent = {m_pictureSize.width * k_samplesPerSide, m_pictureSize.height * k_samplesPerSide}, .usage = gpu::TextureUsage::ColorTarget});

        if(!m_farWall || !commands.beginRendering(m_farWall->getHandle(), gpu::ClearColor{.a = 0.0f}, {.texture = m_depth->getHandle()}))
            return false;

        drawBall(commands, pipeline, gpu::CullMode::Front, push);
        commands.endRendering();
        commands.transition(m_farWall->getHandle(), gpu::TextureState::Sampled);
        return true;
    }

    bool MaterialPreviewRenderer::drawScene(gpu::CommandList& commands, const View& view, const PreviewLook& look, const Material& material, const gpu::GraphicsPipelineDesc& pipeline, const BallPush& push) const
    {
        if(!commands.beginRendering(m_color->getHandle(), gpu::ClearColor{.a = 0.0f}, {.texture = m_depth->getHandle()}))
            return false;

        if(!look.ballOnly)
        {
            FloorPush floor;
            floor.right = view.right;
            floor.texelX = 1.0f / static_cast<float>(m_pictureSize.width * k_samplesPerSide);
            floor.up = view.up;
            floor.texelY = 1.0f / static_cast<float>(m_pictureSize.height * k_samplesPerSide);
            floor.scene = push.mesh.scene;
            floor.tiled = isTranslucent(material) ? 1 : 0;

            drawFullscreen(commands, m_floorPipeline, &floor, sizeof(floor));
        }

        drawBall(commands, pipeline, material.doubleSided && !isTranslucent(material) ? gpu::CullMode::None : gpu::CullMode::Back, push);
        commands.endRendering();
        commands.transition(m_color->getHandle(), gpu::TextureState::Sampled);
        return true;
    }

    bool MaterialPreviewRenderer::drawPicture(gpu::CommandList& commands, const gpu::Texture& picture, TonemapCurve curve) const
    {
        if(!commands.beginRendering(picture.getHandle(), gpu::ClearColor{}))
            return false;

        const PicturePush push{m_color->getIndex(), static_cast<uint32_t>(curve)};
        drawFullscreen(commands, m_picturePipeline, &push, sizeof(push));
        commands.endRendering();
        commands.transition(picture.getHandle(), gpu::TextureState::Sampled);
        return true;
    }

    void MaterialPreviewRenderer::drawBall(gpu::CommandList& commands, const gpu::GraphicsPipelineDesc& pipeline, gpu::CullMode cullMode, const BallPush& push) const
    {
        const MeshSection& section = m_ball.sections.front();

        commands.bindPipeline(pipeline);
        commands.setCullMode(cullMode);
        commands.setFrontFace(gpu::FrontFace::CounterClockwise);
        m_ball.geometry->bind(commands, m_ball.indexType);
        commands.pushConstants(&push, sizeof(push));
        commands.drawIndexed(section.indexCount, section.firstIndex, static_cast<int32_t>(m_ball.firstVertex));
    }

    void MaterialPreviewRenderer::drawFullscreen(gpu::CommandList& commands, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize)
    {
        commands.bindPipeline(pipeline);
        commands.pushConstants(push, pushSize);
        commands.draw(3);
    }
} //namespace vlx::engine

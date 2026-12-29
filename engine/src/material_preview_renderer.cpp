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
        };

        static_assert(offsetof(FloorPush, up) == 16 && offsetof(FloorPush, scene) == 32, "FloorPush must match the push block of preview_floor.frag");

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

        template<typename T>
        uint64_t writeFrameData(gpu::CommandList& commands, const T& data)
        {
            const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(T), 16);

            if(!memory.valid())
                return 0;

            std::memcpy(memory.data, &data, sizeof(T));
            return memory.deviceAddress;
        }
    } //namespace

    std::unique_ptr<MaterialPreviewRenderer> MaterialPreviewRenderer::create(gpu::Device& device)
    {
        auto renderer = std::unique_ptr<MaterialPreviewRenderer>(new MaterialPreviewRenderer(device));

        if(renderer->loadPipelines() && renderer->loadBall() && renderer->createTargets())
            return renderer;

        VLX_ERROR("The material preview could not be started");
        return nullptr;
    }

    MaterialPreviewRenderer::MaterialPreviewRenderer(gpu::Device& device) : m_device(device)
    {

    }

    MaterialPreviewRenderer::~MaterialPreviewRenderer() = default;

    bool MaterialPreviewRenderer::loadPipelines()
    {
        m_shadowPipelines = std::make_unique<MeshPipelines>();
        m_shadowPipelines->opaque = makeMeshPipeline();
        m_shadowPipelines->opaque.depthFormat = k_depthFormat;
        m_shadowPipelines->masked = m_shadowPipelines->opaque;
        m_shadowPipelines->masked.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/shadow_masked.frag.spv");

        gpu::GraphicsPipelineDesc mesh = makeMeshPipeline();
        mesh.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/preview_material.frag.spv");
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

        const auto makeFullscreen = [](const char* shader, gpu::Format format)
        {
            gpu::GraphicsPipelineDesc pipeline;
            pipeline.vertexShader = gpu::loadSpirv(VLX_SHADER_DIR "/fullscreen.vert.spv");
            pipeline.fragmentShader = gpu::loadSpirv(shader);
            pipeline.colorFormat = format;
            pipeline.depthTest = false;
            pipeline.depthWrite = false;
            return pipeline;
        };

        m_floorPipeline = makeFullscreen(VLX_SHADER_DIR "/preview_floor.frag.spv", k_colorFormat);
        m_floorPipeline.depthFormat = k_depthFormat;
        m_surroundingsPipeline = makeFullscreen(VLX_SHADER_DIR "/preview_surroundings.frag.spv", k_colorFormat);
        m_picturePipeline = makeFullscreen(VLX_SHADER_DIR "/preview_picture.frag.spv", k_pictureFormat);

        const bool hasMesh = !mesh.vertexShader.empty() && !mesh.fragmentShader.empty() && !m_shadowPipelines->masked.fragmentShader.empty();
        return hasMesh && !m_floorPipeline.vertexShader.empty() && !m_floorPipeline.fragmentShader.empty() && !m_surroundingsPipeline.fragmentShader.empty() && !m_picturePipeline.fragmentShader.empty();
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
        m_pictureSize = pictureSize;
        return m_color && m_depth;
    }

    void MaterialPreviewRenderer::render(gpu::CommandList& commands, MaterialPreview& preview)
    {
        constexpr float k_shadowMargin = 1.04f;

        const gpu::Extent2D size = preview.m_size;

        if(!preview.m_isOutdated || preview.m_model.materials.empty() || size.width == 0 || size.height == 0)
            return;

        preview.m_isOutdated = false;

        const bool keepsPicture = preview.m_picture && preview.m_pictureSize.width == size.width && preview.m_pictureSize.height == size.height;
        std::unique_ptr<gpu::Texture> picture = keepsPicture ? std::move(preview.m_picture) : gpu::Texture::create(m_device, {.format = k_pictureFormat, .extent = size, .usage = gpu::TextureUsage::ColorTarget});

        if(!picture || !resize(size))
            return;

        const PreviewLook& look = preview.m_look;
        const Material& material = *preview.m_assets.get(preview.m_model.materials.front());
        const math::Vec3 lightDirection = look.light.getDirection();
        const math::Mat4 lightMatrix = makeSunMatrix({0.0f, k_ballRadius, 0.0f}, k_ballRadius * k_shadowMargin, lightDirection, k_shadowResolution, 0.0f);
        const View view = makeView(size);

        const math::Mat4 turn = math::toMat4(math::angleAxis(-0.5f * math::k_pi, {0.0f, 1.0f, 0.0f}));

        ObjectGpuData object;
        object.model = math::translate(math::Mat4(1.0f), {0.0f, k_ballRadius, 0.0f}) * turn;
        object.normalX = math::Vec3(turn[0]);
        object.normalY = math::Vec3(turn[1]);
        object.normalZ = math::Vec3(turn[2]);
        object.grid = m_ball.grid;

        MeshPushConstants push;
        push.objects = writeFrameData(commands, object);
        push.materials = writeFrameData(commands, MaterialGpuData::make(material, preview.m_assets, look.emissiveStrength));
        push.instances = writeFrameData(commands, InstanceGpuData{});
        push.scene = writeScene(commands, view, look.light, lightMatrix);
        push.viewProjection = lightMatrix;

        const bool hasData = push.objects != 0 && push.materials != 0 && push.instances != 0 && push.scene != 0;
        bool isDrawn = hasData && drawSurroundings(commands, look.light) && drawShadow(commands, material, push);

        push.viewProjection = view.viewProjection;
        isDrawn = isDrawn && drawScene(commands, view, material, push) && drawPicture(commands, *picture, look.curve);

        preview.m_isOutdated = !hasData;

        if(!isDrawn && !keepsPicture)
            return;

        preview.m_picture = std::move(picture);
        preview.m_pictureSize = size;
    }

    MaterialPreviewRenderer::View MaterialPreviewRenderer::makeView(gpu::Extent2D size)
    {
        constexpr float k_fieldOfView = 30.0f;
        constexpr float k_distance = 3.1f;
        constexpr float k_height = 13.0f;
        constexpr math::Vec3 k_target(0.0f, 0.45f, 0.0f);

        const float aspect = static_cast<float>(size.width) / static_cast<float>(size.height);
        const float halfHeight = std::tan(math::radians(k_fieldOfView) * 0.5f) / std::min(aspect, 1.0f);
        const float height = math::radians(k_height);

        View view;
        view.position = k_target + math::Vec3(0.0f, std::sin(height), std::cos(height)) * k_distance;
        view.forward = math::normalize(k_target - view.position);

        const math::Vec3 right = math::normalize(math::cross(view.forward, {0.0f, 1.0f, 0.0f}));
        view.right = right * (halfHeight * aspect);
        view.up = math::cross(right, view.forward) * halfHeight;
        view.viewProjection = math::perspective(2.0f * std::atan(halfHeight), aspect, 0.1f, 20.0f) * math::lookAt(view.position, k_target, {0.0f, 1.0f, 0.0f});
        return view;
    }

    uint64_t MaterialPreviewRenderer::writeScene(gpu::CommandList& commands, const View& view, const PreviewLight& light, const math::Mat4& lightMatrix) const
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

    bool MaterialPreviewRenderer::drawShadow(gpu::CommandList& commands, const Material& material, const MeshPushConstants& push) const
    {
        if(!commands.beginRendering(std::span<const gpu::ColorAttachment>{}, {.texture = m_shadowMap->getHandle(), .store = true}))
            return false;

        drawBall(commands, *m_shadowPipelines, material, push);
        commands.endRendering();
        commands.transition(m_shadowMap->getHandle(), gpu::TextureState::Sampled);
        return true;
    }

    bool MaterialPreviewRenderer::drawScene(gpu::CommandList& commands, const View& view, const Material& material, const MeshPushConstants& push) const
    {
        if(!commands.beginRendering(m_color->getHandle(), gpu::ClearColor{}, {.texture = m_depth->getHandle()}))
            return false;

        FloorPush floor;
        floor.right = view.right;
        floor.texelX = 1.0f / static_cast<float>(m_pictureSize.width * k_samplesPerSide);
        floor.up = view.up;
        floor.texelY = 1.0f / static_cast<float>(m_pictureSize.height * k_samplesPerSide);
        floor.scene = push.scene;

        drawFullscreen(commands, m_floorPipeline, &floor, sizeof(floor));
        drawBall(commands, *m_meshPipelines, material, push);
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

    void MaterialPreviewRenderer::drawBall(gpu::CommandList& commands, const MeshPipelines& pipelines, const Material& material, const MeshPushConstants& push) const
    {
        const MeshSection& section = m_ball.sections.front();

        commands.bindPipeline(pipelines.get(material.alphaMode == assets::AlphaMode::Mask, material.subsurface > 0.0f, false));
        commands.setCullMode(material.doubleSided ? gpu::CullMode::None : gpu::CullMode::Back);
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

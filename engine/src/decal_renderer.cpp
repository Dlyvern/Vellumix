#include "decal_renderer.hpp"

#include "look_pipelines.hpp"
#include "render_scene.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/math/frustum.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <utility>

namespace vlx::engine
{
    std::unique_ptr<DecalRenderer> DecalRenderer::create()
    {
        MeshPipelines pipelines;
        gpu::GraphicsPipelineDesc& pipeline = pipelines.opaque;
        pipeline.vertexShader = gpu::loadShader("decal.vert");
        pipeline.fragmentShader = gpu::loadShader("decal.frag");
        pipeline.colorFormat = gpu::Format::RGBA8Srgb;
        pipeline.extraColorFormats = {gpu::Format::RGBA16Sfloat, gpu::Format::RGBA8Unorm, gpu::Format::RGBA16Sfloat};
        pipeline.cullMode = gpu::CullMode::Front;
        pipeline.blendMode = gpu::BlendMode::Premultiplied;
        pipeline.depthTest = false;
        pipeline.depthWrite = false;
        pipeline.depthClamp = true;

        if(pipeline.vertexShader.empty() || pipeline.fragmentShader.empty())
            return nullptr;

        auto renderer = std::unique_ptr<DecalRenderer>(new DecalRenderer());
        renderer->m_pipelines = {std::move(pipelines), &SceneProgram::decal};
        return renderer;
    }

    void DecalRenderer::addPipelines(LookPipelines& looks) const
    {
        looks.addDecal(m_pipelines);
    }

    void DecalRenderer::createTargets(graph::RenderGraph& graph, graph::TargetHandle output, graph::TargetHandle depth)
    {
        const gpu::GraphicsPipelineDesc& pipeline = m_pipelines.getNormal().opaque;

        m_graph = &graph;
        m_output = output;
        m_depth = depth;
        m_color = graph.createTarget({"Decal color", pipeline.colorFormat, {1, 1}});
        m_slope = graph.createTarget({"Decal slope", pipeline.extraColorFormats[0], {1, 1}});
        m_roughness = graph.createTarget({"Decal roughness", pipeline.extraColorFormats[1], {1, 1}});
        m_glow = graph.createTarget({"Decal glow", pipeline.extraColorFormats[2], {1, 1}});
    }

    std::vector<graph::TargetHandle> DecalRenderer::getTargets() const
    {
        return {m_color, m_slope, m_roughness, m_glow};
    }

    void DecalRenderer::releaseTargets() const
    {
        for(const graph::TargetHandle target : getTargets())
            m_graph->resizeTarget(target, {1, 1});
    }

    bool DecalRenderer::render(gpu::CommandList& commands, const RenderScene& scene, const ScenePrograms& programs, const View& view)
    {
        m_pipelines.update(scene.getDecals(), programs);
        chooseVisible(scene.getDecals(), view);

        if(m_visible.empty() || scene.getMaterialsAddress() == 0)
            return false;

        std::vector<gpu::ColorAttachment> colors;

        for(const graph::TargetHandle target : getTargets())
        {
            m_graph->resizeTarget(target, m_graph->getExtent(m_output));
            colors.push_back({m_graph->getTexture(target), gpu::ClearColor{0.0f, 0.0f, 0.0f, 0.0f}});
        }

        const bool hasTargets = std::ranges::all_of(colors, [](const gpu::ColorAttachment& color) { return color.texture.valid(); });
        const uint64_t data = hasTargets ? write(commands, scene, view) : 0;

        if(data == 0 || !commands.beginRendering(colors))
            return false;

        draw(commands, data);
        commands.endRendering();
        return true;
    }

    void DecalRenderer::chooseVisible(std::span<const RenderDecal> decals, const View& view)
    {
        const math::Frustum frustum = math::makeFrustum(view.projection * view.camera->getViewMatrix());
        m_visible.clear();

        for(const RenderDecal& decal : decals)
        {
            if(!math::intersects(frustum, decal.bounds))
                continue;

            if(const float strength = decal.getStrength(view.projection, view.camera->getPosition()); strength > 0.0f)
                m_visible.push_back({&decal, strength});
        }
    }

    DecalRenderer::DecalGpuData DecalRenderer::makeData(const VisibleDecal& visible, const math::Mat4& worldToClip, const math::Vec3& cameraPosition)
    {
        const RenderDecal& decal = *visible.decal;
        math::Mat4 box = decal.box;
        box[3] -= math::Vec4(cameraPosition, 0.0f);

        DecalGpuData data;
        data.worldToBox = math::inverse(box);
        data.right = math::normalize(math::Vec3(box[0]));
        data.up = math::normalize(math::Vec3(box[1]));
        data.facing = math::normalize(math::Vec3(box[2]));
        data.materialIndex = decal.materialIndex;
        data.strength = visible.strength;
        data.softEnds = decal.softEnds;
        data.angleFade = decal.getAngleFade();

        if(math::isMirrored(box))
            box[0] = -box[0];

        data.boxToClip = worldToClip * box;
        return data;
    }

    uint64_t DecalRenderer::write(gpu::CommandList& commands, const RenderScene& scene, const View& view) const
    {
        struct DecalViewGpuData
        {
            math::Mat4 clipToWorld{1.0f};
            uint64_t materials{0};
            uint64_t decals{0};
            uint64_t boxValues{0};
            math::Vec2 size{1.0f};
            uint32_t depthTexture{0};
            float textureBias{0.0f};
            float materialTime{0.0f};
            float exposure{1.0f};
        };

        static_assert(offsetof(DecalViewGpuData, decals) == 72 && offsetof(DecalViewGpuData, size) == 88 && offsetof(DecalViewGpuData, textureBias) == 100 && offsetof(DecalViewGpuData, materialTime) == 104 && offsetof(DecalViewGpuData, exposure) == 108,"DecalViewGpuData must match DecalView in decal_data.glsl");
        static_assert(sizeof(DecalGpuData) == 192 && offsetof(DecalGpuData, materialIndex) == 140 && offsetof(DecalGpuData, strength) == 156 && offsetof(DecalGpuData, softEnds) == 172 && offsetof(DecalGpuData, angleFade) == 176, "DecalGpuData must match Decal in decal_data.glsl");

        const gpu::FrameMemory decals = commands.allocateFrameMemory(m_visible.size() * sizeof(DecalGpuData), 16);
        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(DecalViewGpuData), 16);

        if(!decals.valid() || !memory.valid())
            return 0;

        const math::Mat4 rotation = math::Mat4(math::Mat3(view.camera->getViewMatrix()));
        const math::Mat4 worldToClip = view.projection * rotation;

        for(size_t i = 0; i < m_visible.size(); ++i)
        {
            const DecalGpuData data = makeData(m_visible[i], worldToClip, view.camera->getPosition());
            std::memcpy(static_cast<std::byte*>(decals.data) + i * sizeof(data), &data, sizeof(data));
        }

        const gpu::Extent2D extent = m_graph->getExtent(m_depth);

        DecalViewGpuData data;
        data.clipToWorld = math::transpose(rotation) * math::inverse(view.projection);
        data.materials = scene.getMaterialsAddress();
        data.decals = decals.deviceAddress;
        data.boxValues = scene.getBoxValuesAddress();
        data.size = {static_cast<float>(extent.width), static_cast<float>(extent.height)};
        data.depthTexture = m_graph->getTextureIndex(m_depth);
        data.textureBias = view.textureBias;
        data.materialTime = scene.getMaterialTime();
        data.exposure = view.camera->getExposureScale();

        std::memcpy(memory.data, &data, sizeof(data));
        return memory.deviceAddress;
    }

    void DecalRenderer::draw(gpu::CommandList& commands, uint64_t data) const
    {
        constexpr std::array<uint16_t, 36> k_boxIndices
        {
            0, 2, 1, 1, 2, 3,
            4, 5, 6, 5, 7, 6,
            0, 4, 2, 2, 4, 6,
            1, 3, 5, 3, 7, 5,
            0, 1, 4, 1, 5, 4,
            2, 6, 3, 3, 6, 7
        };

        const gpu::FrameMemory indices = commands.allocateFrameMemory(sizeof(k_boxIndices), 16);

        if(!indices.valid())
            return;

        std::memcpy(indices.data, k_boxIndices.data(), sizeof(k_boxIndices));
        commands.bindIndexBuffer(indices, gpu::IndexType::Uint16);

        for(size_t first = 0; first < m_visible.size();)
        {
            const ProgramId program = m_visible[first].decal->program;
            size_t last = first + 1;

            while(last < m_visible.size() && m_visible[last].decal->program == program)
                ++last;

            commands.bindPipeline(m_pipelines.get(program).opaque);
            commands.pushConstants(&data, sizeof(data));
            commands.drawIndexed(static_cast<uint32_t>(k_boxIndices.size()), 0, 0, static_cast<uint32_t>(last - first), static_cast<uint32_t>(first));
            first = last;
        }
    }

    uint32_t DecalRenderer::getColorTexture() const
    {
        return m_graph->getTextureIndex(m_color);
    }

    uint32_t DecalRenderer::getSlopeTexture() const
    {
        return m_graph->getTextureIndex(m_slope);
    }

    uint32_t DecalRenderer::getRoughnessTexture() const
    {
        return m_graph->getTextureIndex(m_roughness);
    }

    uint32_t DecalRenderer::getGlowTexture() const
    {
        return m_graph->getTextureIndex(m_glow);
    }
} //namespace vlx::engine

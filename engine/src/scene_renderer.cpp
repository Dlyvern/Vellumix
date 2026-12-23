#include "engine/scene_renderer.hpp"

#include "engine/assets/model_data.hpp"
#include "engine/components/static_mesh.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace vlx::engine
{
    namespace
    {
        constexpr uint32_t k_noTexture = 0xFFFFFFFFu;
        constexpr uint32_t k_alphaMaskConstant = 0;

        constexpr uint32_t k_noMaterialSlot = 0xFFFFFFFFu;

        struct PushConstants
        {
            math::Mat4 viewProjection;
            uint64_t objects;
            uint64_t materials;
            uint32_t materialIndex;
        };

        static_assert(offsetof(PushConstants, materials) == 72 && offsetof(PushConstants, materialIndex) == 80, "PushConstants must match the shader push block");

        std::vector<uint32_t> loadSpirv(const std::filesystem::path& path)
        {
            std::ifstream file(path, std::ios::binary | std::ios::ate);

            if(!file)
            {
                VLX_ERROR("Failed to open shader: {}", path.string());
                return {};
            }

            const auto size = static_cast<size_t>(file.tellg());

            std::vector<uint32_t> code(size / sizeof(uint32_t));

            file.seekg(0);
            file.read(reinterpret_cast<char*>(code.data()), code.size() * sizeof(uint32_t));

            return code;
        }

        uint64_t makeSortKey(bool masked, uint32_t meshIndex, uint32_t materialIndex)
        {
            return (uint64_t(masked) << 63) | (uint64_t(meshIndex & 0x7FFFFFFFu) << 32) | materialIndex;
        }
    } //namespace

    std::unique_ptr<SceneRenderer> SceneRenderer::create(AssetStore& store, gpu::Format colorFormat, gpu::Format depthFormat)
    {
        using Vertex = assets::MeshVertex;

        static_assert(sizeof(ObjectData) == 112, "ObjectData must match the shader ObjectData struct");
        static_assert(sizeof(MaterialGpuData) == 16, "MaterialGpuData must match the shader MaterialData struct");

        gpu::GraphicsPipelineDesc opaque;
        opaque.vertexShader = loadSpirv(VLX_SHADER_DIR "/static_mesh.vert.spv");
        opaque.fragmentShader = loadSpirv(VLX_SHADER_DIR "/static_mesh.frag.spv");

        if(opaque.vertexShader.empty() || opaque.fragmentShader.empty())
            return nullptr;

        opaque.colorFormat = colorFormat;
        opaque.depthFormat = depthFormat;
        opaque.cullMode = gpu::CullMode::Back;
        opaque.vertexStride = sizeof(Vertex);
        opaque.vertexAttributes =
        {
            {0, gpu::VertexFormat::Float3, offsetof(Vertex, position)},
            {1, gpu::VertexFormat::Float3, offsetof(Vertex, normal)},
            {2, gpu::VertexFormat::Float2, offsetof(Vertex, uv)},
        };

        gpu::GraphicsPipelineDesc masked = opaque;
        masked.cullMode = gpu::CullMode::None;
        masked.constants = {{k_alphaMaskConstant, 1}};

        auto renderer = std::unique_ptr<SceneRenderer>(new SceneRenderer(store));
        renderer->m_opaquePipeline = std::move(opaque);
        renderer->m_maskedPipeline = std::move(masked);
        return renderer;
    }

    SceneRenderer::SceneRenderer(AssetStore& store) : m_assets(store)
    {

    }

    void SceneRenderer::addPasses(graph::RenderGraph& graph, graph::TargetHandle output)
    {
        m_depth = graph.createTarget({"Scene depth", graph::RenderGraph::k_depthFormat, {}, output});

        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Scene";
        pass->color = output;
        pass->depth = m_depth;
        pass->clear = {0.1f, 0.1f, 0.12f, 1.0f};
        pass->execute = [this](gpu::CommandList& commands)
        {
            if(m_scene && m_camera)
                render(commands, *m_scene, *m_camera);
        };

        graph.addPass(std::move(pass));
    }

    void SceneRenderer::setScene(Scene* scene)
    {
        m_scene = scene;
    }

    void SceneRenderer::setCamera(const Camera* camera)
    {
        m_camera = camera;
    }

    void SceneRenderer::render(gpu::CommandList& commands, Scene& scene, const Camera& camera)
    {
        const math::Mat4 viewProjection = camera.getProjectionMatrix() * camera.getViewMatrix();

        buildDrawList(scene);
        recordDrawList(commands, viewProjection);
    }

    void SceneRenderer::buildDrawList(Scene& scene)
    {
        m_drawItems.clear();
        m_objects.clear();
        m_materials.clear();
        std::fill(m_materialSlots.begin(), m_materialSlots.end(), k_noMaterialSlot);

        m_materials.push_back({k_noTexture, k_noTexture, 0.5f, 0});

        scene.each<components::StaticMesh>([this](Entity entity, components::StaticMesh& staticMesh)
        {
            const Mesh* mesh = m_assets.get(staticMesh.mesh);

            if(!mesh)
                return;

            const math::Mat4 model = entity.transform().matrix();
            const math::Mat3 normalMatrix = math::Mat3(math::transpose(math::inverse(model)));

            const uint32_t objectIndex = static_cast<uint32_t>(m_objects.size());

            ObjectData& objectData = m_objects.emplace_back();
            objectData.model = model;
            objectData.normalMatrix[0] = math::Vec4(normalMatrix[0], 0.0f);
            objectData.normalMatrix[1] = math::Vec4(normalMatrix[1], 0.0f);
            objectData.normalMatrix[2] = math::Vec4(normalMatrix[2], 0.0f);

            for(const MeshSection& section : mesh->sections)
            {
                const Material* material = m_assets.get(section.material);
                const bool isMasked = material && material->alphaMode == assets::AlphaMode::Mask;
                const uint32_t materialIndex = material ? getMaterialIndex(section.material) : 0;

                const uint64_t key = makeSortKey(isMasked, staticMesh.mesh.index, materialIndex);

                m_drawItems.push_back({key, mesh, section.firstIndex, section.indexCount, materialIndex, objectIndex});
            }
        });

        std::sort(m_drawItems.begin(), m_drawItems.end(), [](const DrawItem& a, const DrawItem& b)
        {
            return a.sortKey != b.sortKey ? a.sortKey < b.sortKey : a.firstIndex < b.firstIndex;
        });
    }

    uint32_t SceneRenderer::getMaterialIndex(MaterialId id)
    {
        if(id.index >= m_materialSlots.size())
            m_materialSlots.resize(id.index + 1, k_noMaterialSlot);

        uint32_t& slot = m_materialSlots[id.index];

        if(slot != k_noMaterialSlot)
            return slot;

        const Material* material = m_assets.get(id);
        const gpu::Texture* baseColor = m_assets.get(material->baseColor);
        const gpu::Texture* normal = m_assets.get(material->normal);

        slot = static_cast<uint32_t>(m_materials.size());
        m_materials.push_back({baseColor ? baseColor->getIndex() : k_noTexture, normal ? normal->getIndex() : k_noTexture, material->alphaCutoff, 0});

        return slot;
    }

    void SceneRenderer::recordDrawList(gpu::CommandList& commands, const math::Mat4& viewProjection)
    {
        const Mesh* boundMesh = nullptr;
        int boundPipeline = -1;

        if(m_drawItems.empty())
            return;

        const uint64_t size = m_drawItems.size() * sizeof(ObjectData);
        const gpu::FrameMemory memory = commands.allocateFrameMemory(size, 16);
        if(!memory.valid())
            return;

        const gpu::FrameMemory materialMemory = commands.allocateFrameMemory(m_materials.size() * sizeof(MaterialGpuData), 16);
        if(!materialMemory.valid())
            return;

        std::memcpy(materialMemory.data, m_materials.data(), m_materials.size() * sizeof(MaterialGpuData));

        auto* instances = static_cast<ObjectData*>(memory.data);

        for(size_t i = 0; i < m_drawItems.size(); ++i)
            instances[i] = m_objects[m_drawItems[i].objectIndex];

        size_t start = 0;

        while(start < m_drawItems.size())
        {
            const DrawItem& first = m_drawItems[start];

            size_t end = start + 1;
            while(end < m_drawItems.size() && sameDraw(first, m_drawItems[end]))
                ++end;

            const int pipeline = static_cast<int>(first.sortKey >> 63);

            if(pipeline != boundPipeline)
            {
                commands.bindPipeline(pipeline == 1 ? m_maskedPipeline : m_opaquePipeline);
                boundPipeline = pipeline;
                boundMesh = nullptr;
            }

            if(first.mesh != boundMesh)
            {
                commands.bindVertexBuffer(*first.mesh->vertexBuffer);
                commands.bindIndexBuffer(*first.mesh->indexBuffer);
                boundMesh = first.mesh;
            }

            PushConstants push;
            push.viewProjection = viewProjection;
            push.objects = memory.deviceAddress;
            push.materials = materialMemory.deviceAddress;
            push.materialIndex = first.materialIndex;

            commands.pushConstants(&push, sizeof(push));
            commands.drawIndexed(first.indexCount, first.firstIndex, 0, static_cast<uint32_t>(end - start), static_cast<uint32_t>(start));

            start = end;
        }
    }
} //namespace vlx::engine

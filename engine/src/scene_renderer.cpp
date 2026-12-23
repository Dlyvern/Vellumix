#include "engine/scene_renderer.hpp"

#include "engine/assets/model_data.hpp"
#include "engine/components/static_mesh.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace vlx::engine
{
    namespace
    {
        constexpr uint32_t k_noTexture = 0xFFFFFFFFu;
        constexpr uint32_t k_alphaMaskConstant = 0;

        struct PushConstants
        {
            math::Mat4 mvp;
            math::Vec4 normalMatrix[3];
            uint32_t textureIndex;
            float alphaCutoff;
        };

        static_assert(sizeof(PushConstants) == 120, "PushConstants must match the shader push block");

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

        uint64_t makeSortKey(bool masked, uint32_t meshIndex, uint32_t textureIndex)
        {
            return (uint64_t(masked) << 63) | (uint64_t(meshIndex & 0x7FFFFFFFu) << 32) | textureIndex;
        }
    } //namespace

    std::unique_ptr<SceneRenderer> SceneRenderer::create(AssetStore& store, gpu::Format colorFormat, gpu::Format depthFormat)
    {
        using Vertex = assets::MeshVertex;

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

    void SceneRenderer::addPasses(graph::RenderGraph& graph)
    {
        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Scene";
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
                const gpu::Texture* baseColor = material ? m_assets.get(material->baseColor) : nullptr;
                const bool isMasked = material && material->alphaMode == assets::AlphaMode::Mask;
                const uint32_t slot = baseColor ? baseColor->getIndex() : k_noTexture;
                const float cutoff = material ? material->alphaCutoff : 0.5f;

                const uint64_t key = makeSortKey(isMasked, staticMesh.mesh.index, slot);

                m_drawItems.push_back({key, mesh, section.firstIndex, section.indexCount, slot, cutoff, objectIndex});
            }
        });

        std::sort(m_drawItems.begin(), m_drawItems.end(), [](const DrawItem& a, const DrawItem& b)
        {
            return a.sortKey < b.sortKey;
        });
    }

    void SceneRenderer::recordDrawList(gpu::CommandList& commands, const math::Mat4& viewProjection)
    {
        const Mesh* boundMesh = nullptr;
        int boundPipeline = -1;

        for(const DrawItem& item : m_drawItems)
        {
            const int pipeline = static_cast<int>(item.sortKey >> 63);

            if(pipeline != boundPipeline)
            {
                commands.bindPipeline(pipeline == 1 ? m_maskedPipeline : m_opaquePipeline);
                boundPipeline = pipeline;
                boundMesh = nullptr;
            }

            if(item.mesh != boundMesh)
            {
                commands.bindVertexBuffer(*item.mesh->vertexBuffer);
                commands.bindIndexBuffer(*item.mesh->indexBuffer);
                boundMesh = item.mesh;
            }

            const ObjectData& object = m_objects[item.objectIndex];

            PushConstants push;
            push.mvp = viewProjection * object.model;
            push.normalMatrix[0] = object.normalMatrix[0];
            push.normalMatrix[1] = object.normalMatrix[1];
            push.normalMatrix[2] = object.normalMatrix[2];
            push.textureIndex = item.textureIndex;
            push.alphaCutoff = item.alphaCutoff;

            commands.pushConstants(&push, sizeof(push));
            commands.drawIndexed(item.indexCount, item.firstIndex);
        }
    }
} //namespace vlx::engine

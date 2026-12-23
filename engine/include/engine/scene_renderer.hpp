#ifndef VLX_ENGINE_SCENE_RENDERER_HPP
#define VLX_ENGINE_SCENE_RENDERER_HPP

#include "engine/asset_store.hpp"
#include "engine/camera.hpp"
#include "engine/scene.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class SceneRenderer
    {
    public:
        static std::unique_ptr<SceneRenderer> create(AssetStore& store, gpu::Format colorFormat, gpu::Format depthFormat);

        SceneRenderer(const SceneRenderer&) = delete;
        SceneRenderer& operator=(const SceneRenderer&) = delete;

        void addPasses(graph::RenderGraph& graph, graph::TargetHandle output);

        void setScene(Scene* scene);
        void setCamera(const Camera* camera);

        void render(gpu::CommandList& commands, Scene& scene, const Camera& camera);

    private:
        struct ObjectData
        {
            math::Mat4 model;
            math::Vec4 normalMatrix[3];
        };

        struct MaterialGpuData
        {
            uint32_t baseColorTexture{0};
            uint32_t normalTexture{0};
            float alphaCutoff{0.5f};
            uint32_t padding{0};
        };

        struct DrawItem
        {
            uint64_t sortKey{0};
            const Mesh* mesh{nullptr};
            uint32_t firstIndex{0};
            uint32_t indexCount{0};
            uint32_t materialIndex{0};
            uint32_t objectIndex{0};
        };

        explicit SceneRenderer(AssetStore& store);

        void buildDrawList(Scene& scene);
        uint32_t getMaterialIndex(MaterialId id);
        void recordDrawList(gpu::CommandList& commands, const math::Mat4& viewProjection);

        static bool sameDraw(const DrawItem& a, const DrawItem& b)
        {
            return (a.sortKey >> 63) == (b.sortKey >> 63) && a.mesh == b.mesh && a.firstIndex == b.firstIndex && a.indexCount == b.indexCount && a.materialIndex == b.materialIndex;
        }

        AssetStore& m_assets;
        Scene* m_scene{nullptr};
        const Camera* m_camera{nullptr};
        graph::TargetHandle m_depth;
        gpu::GraphicsPipelineDesc m_opaquePipeline;
        gpu::GraphicsPipelineDesc m_maskedPipeline;
        std::vector<ObjectData> m_objects;
        std::vector<DrawItem> m_drawItems;
        std::vector<MaterialGpuData> m_materials;
        std::vector<uint32_t> m_materialSlots;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_RENDERER_HPP

#ifndef VLX_ENGINE_SCENE_RENDERER_HPP
#define VLX_ENGINE_SCENE_RENDERER_HPP

#include "engine/asset_store.hpp"
#include "engine/camera.hpp"
#include "engine/scene.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"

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

        void addPasses(graph::RenderGraph& graph);

        void setScene(Scene* scene);
        void setCamera(const Camera* camera);

        void render(gpu::CommandList& commands, Scene& scene, const Camera& camera);

    private:
        struct ObjectData
        {
            math::Mat4 model;
            math::Vec4 normalMatrix[3];
        };

        struct DrawItem
        {
            uint64_t sortKey{0};
            const Mesh* mesh{nullptr};
            uint32_t firstIndex{0};
            uint32_t indexCount{0};
            uint32_t textureIndex{0};
            float alphaCutoff{0.5f};
            uint32_t objectIndex{0};
        };

        explicit SceneRenderer(AssetStore& store);

        void buildDrawList(Scene& scene);
        void recordDrawList(gpu::CommandList& commands, const math::Mat4& viewProjection);

        AssetStore& m_assets;
        Scene* m_scene{nullptr};
        const Camera* m_camera{nullptr};
        gpu::GraphicsPipelineDesc m_opaquePipeline;
        gpu::GraphicsPipelineDesc m_maskedPipeline;
        std::vector<ObjectData> m_objects;
        std::vector<DrawItem> m_drawItems;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_RENDERER_HPP

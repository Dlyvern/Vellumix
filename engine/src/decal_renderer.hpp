#ifndef VLX_ENGINE_DECAL_RENDERER_HPP
#define VLX_ENGINE_DECAL_RENDERER_HPP

#include "program_pipelines.hpp"
#include "render_decal.hpp"

#include "engine/camera.hpp"
#include "engine/scene_programs.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class LookPipelines;
    class RenderScene;

    class DecalRenderer
    {
    public:
        struct View
        {
            const Camera* camera{nullptr};
            math::Mat4 projection{1.0f};
            float textureBias{0.0f};
        };

        static std::unique_ptr<DecalRenderer> create();
        void addPipelines(LookPipelines& looks) const;

        void createTargets(graph::RenderGraph& graph, graph::TargetHandle output, graph::TargetHandle depth);
        std::vector<graph::TargetHandle> getTargets() const;
        void releaseTargets() const;

        [[nodiscard]] bool render(gpu::CommandList& commands, const RenderScene& scene, const ScenePrograms& programs, const View& view);

        uint32_t getColorTexture() const;
        uint32_t getSlopeTexture() const;
        uint32_t getRoughnessTexture() const;
        uint32_t getGlowTexture() const;

    private:
        struct DecalGpuData
        {
            math::Mat4 boxToClip{1.0f};
            math::Mat4 worldToBox{1.0f};
            math::Vec3 right{0.0f};
            uint32_t materialIndex{0};
            math::Vec3 up{0.0f};
            float strength{1.0f};
            math::Vec3 facing{0.0f};
            float softEnds{0.0f};
            math::Vec2 angleFade{0.0f, 1.0f};
            math::Vec2 padding{0.0f};
        };

        struct VisibleDecal
        {
            const RenderDecal* decal{nullptr};
            float strength{1.0f};
        };

        DecalRenderer() = default;

        static DecalGpuData makeData(const VisibleDecal& visible, const math::Mat4& worldToClip, const math::Vec3& cameraPosition);

        void chooseVisible(std::span<const RenderDecal> decals, const View& view);
        uint64_t write(gpu::CommandList& commands, const RenderScene& scene, const View& view) const;
        void draw(gpu::CommandList& commands, uint64_t data) const;

        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_output;
        graph::TargetHandle m_depth;
        graph::TargetHandle m_color;
        graph::TargetHandle m_slope;
        graph::TargetHandle m_roughness;
        graph::TargetHandle m_glow;

        ProgramPipelines m_pipelines;
        std::vector<VisibleDecal> m_visible;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_DECAL_RENDERER_HPP

#ifndef VLX_ENGINE_SCENE_SURFACE_HPP
#define VLX_ENGINE_SCENE_SURFACE_HPP

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <cstdint>
#include <vector>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class SceneSurface
    {
    public:
        static std::vector<gpu::Format> getFormats(bool withSubsurface);

        void createTargets(graph::RenderGraph& graph, graph::TargetHandle color);
        std::vector<graph::TargetHandle> getReadTargets() const;

        [[nodiscard]] bool prepareTargets(bool withSubsurface);
        void releaseTargets();

        void addAttachments(std::vector<gpu::ColorAttachment>& colors) const;

        bool hasSubsurface() const;
        uint32_t getNormalTexture() const;
        uint32_t getMirrorTexture() const;
        uint32_t getDiffuseTexture() const;
        uint32_t getSmoothNormalTexture() const;
        uint32_t getSubsurfaceTexture() const;

    private:
        std::vector<graph::TargetHandle> getUsedTargets() const;

        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_color;
        graph::TargetHandle m_normal;
        graph::TargetHandle m_mirror;
        graph::TargetHandle m_diffuse;
        graph::TargetHandle m_smoothNormal;
        graph::TargetHandle m_subsurface;
        bool m_hasSubsurface{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_SURFACE_HPP

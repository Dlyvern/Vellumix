#ifndef VLX_ENGINE_BLOOM_HPP
#define VLX_ENGINE_BLOOM_HPP

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <array>
#include <cstdint>
#include <memory>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    struct BloomSettings
    {
        bool enabled{true};
        float strength{0.04f};
        float radius{0.7f};

        bool operator==(const BloomSettings&) const = default;
    };

    class Bloom
    {
    public:
        static std::unique_ptr<Bloom> create(gpu::Format colorFormat);
        void preparePipelines(gpu::Device& device) const;

        Bloom(const Bloom&) = delete;
        Bloom& operator=(const Bloom&) = delete;

        void addPasses(graph::RenderGraph& graph, graph::TargetHandle color);

        void setColor(graph::TargetHandle color);
        graph::TargetHandle getColor() const;

        void setVisible(bool visible);
        bool isVisible() const;

        void setSettings(const BloomSettings& settings);
        const BloomSettings& getSettings() const;

        static constexpr uint32_t k_levelCount = 6;

    private:
        Bloom() = default;

        void render(gpu::CommandList& commands);
        void resizeLevels(gpu::Extent2D full);
        bool downsample(gpu::CommandList& commands, graph::TargetHandle source, graph::TargetHandle target, bool damp);
        bool upsample(gpu::CommandList& commands, graph::TargetHandle source, graph::TargetHandle target, float weight);

        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_color;
        std::array<graph::TargetHandle, k_levelCount> m_levels;
        gpu::GraphicsPipelineDesc m_downsamplePipeline;
        gpu::GraphicsPipelineDesc m_upsamplePipeline;
        BloomSettings m_settings;
        bool m_visible{true};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_BLOOM_HPP

#ifndef VLX_ENGINE_AUTO_EXPOSURE_HPP
#define VLX_ENGINE_AUTO_EXPOSURE_HPP

#include "vellumix/gpu/buffer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/command_queue.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class Camera;

    struct AutoExposureSettings
    {
        bool enabled{true};
        float compensation{0.0f};
        float minimum{0.0f};
        float maximum{18.0f};
        float speed{3.0f};

        bool operator==(const AutoExposureSettings&) const = default;
    };

    class AutoExposure
    {
    public:
        static std::unique_ptr<AutoExposure> create(gpu::Device& device);
        void preparePipelines(gpu::Device& device) const;

        AutoExposure(const AutoExposure&) = delete;
        AutoExposure& operator=(const AutoExposure&) = delete;

        void addPasses(graph::RenderGraph& graph, graph::TargetHandle color);

        void setCamera(const Camera* camera);
        void resetHistory();

        void setMeasuring(bool measuring);
        bool isMeasuring() const;

        void setSettings(const AutoExposureSettings& settings);
        const AutoExposureSettings& getSettings() const;

        float adapt(float exposure, float seconds);

    private:
        struct Sample
        {
            float luminance{0.0f};
            float weight{0.0f};
        };

        struct Readback
        {
            std::unique_ptr<gpu::Buffer> buffer;
            float exposureScale{0.0f};
            bool pending{false};
        };

        AutoExposure() = default;

        void render(gpu::CommandList& commands);
        bool measure(gpu::CommandList& commands);
        void collect(Readback& readback);

        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_color;
        graph::TargetHandle m_meter;
        gpu::GraphicsPipelineDesc m_pipeline;
        const Camera* m_camera{nullptr};
        AutoExposureSettings m_settings;
        std::array<Readback, gpu::CommandQueue::k_framesInFlight> m_readbacks;
        std::vector<Sample> m_samples;
        std::optional<float> m_luminance;
        uint64_t m_frame{0};
        bool m_measuring{true};
        bool m_adapted{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_AUTO_EXPOSURE_HPP

#ifndef VLX_EDITOR_VIEWPORT_CAPTURE_HPP
#define VLX_EDITOR_VIEWPORT_CAPTURE_HPP

#include "image.hpp"

#include "vellumix/gpu/buffer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <cstdint>
#include <memory>
#include <string>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::editor
{
    class ViewportCapture
    {
    public:
        enum class Status
        {
            Pending,
            Done,
            Failed
        };

        struct Capture
        {
            Status status{Status::Pending};
            uint64_t frame{0};
            Image image;
        };

        static std::unique_ptr<ViewportCapture> create(gpu::Device& device, gpu::Format viewportFormat);

        ViewportCapture(const ViewportCapture&) = delete;
        ViewportCapture& operator=(const ViewportCapture&) = delete;

        void addPasses(graph::RenderGraph& graph, graph::TargetHandle picture, std::string name);

        std::shared_ptr<const Capture> request();

        uint64_t getDrawnFrames() const;

    private:
        ViewportCapture(gpu::Device& device, gpu::Format viewportFormat);

        void copy(gpu::CommandList& commands, gpu::TextureHandle texture, gpu::Extent2D extent);
        void collect();

        gpu::Device& m_device;
        gpu::Format m_format{gpu::Format::Undefined};

        std::shared_ptr<Capture> m_requested;
        std::shared_ptr<Capture> m_copied;
        std::unique_ptr<gpu::Buffer> m_readback;

        uint64_t m_frame{0};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_VIEWPORT_CAPTURE_HPP

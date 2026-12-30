#ifndef VLX_EDITOR_WINDOW_CAPTURE_HPP
#define VLX_EDITOR_WINDOW_CAPTURE_HPP

#include "viewport_capture.hpp"

#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <memory>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::editor
{
    class WindowCapture
    {
    public:
        static std::unique_ptr<WindowCapture> create(gpu::Device& device, gpu::Format windowFormat);

        WindowCapture(const WindowCapture&) = delete;
        WindowCapture& operator=(const WindowCapture&) = delete;

        void addPasses(graph::RenderGraph& graph, const graph::RenderGraphPass& windowPass);
        void update(graph::RenderGraph& graph);

        std::shared_ptr<const ViewportCapture::Capture> request();

    private:
        WindowCapture(std::unique_ptr<ViewportCapture> capture, gpu::Format windowFormat);

        std::unique_ptr<ViewportCapture> m_capture;
        gpu::Format m_format{gpu::Format::Undefined};
        graph::TargetHandle m_picture;
        graph::PassGroupHandle m_passes;
        std::shared_ptr<const ViewportCapture::Capture> m_requested;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_WINDOW_CAPTURE_HPP

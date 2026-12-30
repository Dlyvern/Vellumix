#include "window_capture.hpp"

#include "vellumix/graph/render_graph.hpp"

#include <utility>

namespace vlx::editor
{
    std::unique_ptr<WindowCapture> WindowCapture::create(gpu::Device& device, gpu::Format windowFormat)
    {
        auto capture = ViewportCapture::create(device, windowFormat);

        if(!capture)
            return nullptr;

        return std::unique_ptr<WindowCapture>(new WindowCapture(std::move(capture), windowFormat));
    }

    WindowCapture::WindowCapture(std::unique_ptr<ViewportCapture> capture, gpu::Format windowFormat) : m_capture(std::move(capture)), m_format(windowFormat)
    {

    }

    void WindowCapture::addPasses(graph::RenderGraph& graph, const graph::RenderGraphPass& windowPass)
    {
        m_picture = graph.createTarget({"Window picture", m_format, {}});
        m_passes = graph.beginGroup();

        auto pass = std::make_unique<graph::RenderGraphPass>(windowPass);
        pass->name = "Window picture";
        pass->color = m_picture;
        graph.addPass(std::move(pass));

        m_capture->addPasses(graph, m_picture, "Window capture");
        graph.endGroup();
        graph.setEnabled(m_passes, false);
    }

    void WindowCapture::update(graph::RenderGraph& graph)
    {
        if(m_requested && m_requested->status != ViewportCapture::Status::Pending)
            m_requested.reset();

        const bool isNeeded = m_requested != nullptr;
        graph.setEnabled(m_passes, isNeeded);
        graph.resizeTarget(m_picture, isNeeded ? graph.getExtent(graph.getBackbuffer()) : gpu::Extent2D{});
    }

    std::shared_ptr<const ViewportCapture::Capture> WindowCapture::request()
    {
        m_requested = m_capture->request();
        return m_requested;
    }
} //namespace vlx::editor

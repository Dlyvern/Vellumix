#include "viewport_capture.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/gpu/command_queue.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <utility>

namespace vlx::editor
{
    namespace
    {
        constexpr uint32_t k_pixelSize = 4;
    } //namespace

    std::unique_ptr<ViewportCapture> ViewportCapture::create(gpu::Device& device, gpu::Format viewportFormat)
    {
        if(viewportFormat != gpu::Format::BGRA8Srgb && viewportFormat != gpu::Format::RGBA8Srgb && viewportFormat != gpu::Format::RGBA8Unorm)
        {
            VLX_ERROR("Viewport capture does not support this viewport format");
            return nullptr;
        }

        return std::unique_ptr<ViewportCapture>(new ViewportCapture(device, viewportFormat));
    }

    ViewportCapture::ViewportCapture(gpu::Device& device, gpu::Format viewportFormat) : m_device(device), m_format(viewportFormat)
    {

    }

    void ViewportCapture::addPasses(graph::RenderGraph& graph, graph::TargetHandle picture, std::string name)
    {
        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = std::move(name);
        pass->execute = [this, &graph, picture](gpu::CommandList& commands)
        {
            ++m_frame;
            collect();

            if(m_requested && !m_copied)
                copy(commands, graph.getTexture(picture), graph.getExtent(picture));
        };

        graph.addPass(std::move(pass));
    }

    std::shared_ptr<const ViewportCapture::Capture> ViewportCapture::request()
    {
        if(!m_requested)
            m_requested = std::make_shared<Capture>();

        return m_requested;
    }

    uint64_t ViewportCapture::getDrawnFrames() const
    {
        return m_frame;
    }

    void ViewportCapture::copy(gpu::CommandList& commands, gpu::TextureHandle texture, gpu::Extent2D extent)
    {
        const uint64_t size = uint64_t(extent.width) * extent.height * k_pixelSize;

        if(texture.valid() && size > 0)
            m_readback = gpu::Buffer::create(m_device, {gpu::BufferUsage::Readback, nullptr, size});

        if(!m_readback)
        {
            m_requested->status = Status::Failed;
            m_requested.reset();
            return;
        }

        commands.copyToBuffer(texture, *m_readback);

        m_copied = std::move(m_requested);
        m_copied->image.width = extent.width;
        m_copied->image.height = extent.height;
        m_copied->frame = m_frame;
    }

    void ViewportCapture::collect()
    {
        if(!m_copied || m_frame < m_copied->frame + gpu::CommandQueue::k_framesInFlight)
            return;

        const std::shared_ptr<Capture> capture = std::move(m_copied);
        const std::unique_ptr<gpu::Buffer> readback = std::move(m_readback);

        const auto* pixels = static_cast<const uint8_t*>(readback->getMappedData());

        if(!pixels)
        {
            VLX_ERROR("Viewport capture readback buffer is not mapped");
            capture->status = Status::Failed;
            return;
        }

        const size_t count = size_t(capture->image.width) * capture->image.height;
        const bool swapRedAndBlue = m_format == gpu::Format::BGRA8Srgb;

        capture->image.rgb.resize(count * 3);

        for(size_t i = 0; i < count; ++i)
        {
            const uint8_t* pixel = pixels + i * k_pixelSize;
            uint8_t* output = capture->image.rgb.data() + i * 3;

            output[0] = pixel[swapRedAndBlue ? 2 : 0];
            output[1] = pixel[1];
            output[2] = pixel[swapRedAndBlue ? 0 : 2];
        }

        capture->status = Status::Done;
    }
} //namespace vlx::editor

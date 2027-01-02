#include "surface_picker.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/gpu/command_queue.hpp"
#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <cstring>
#include <utility>

namespace vlx::editor
{
    static constexpr gpu::Extent2D k_extent{SurfaceDepths::k_perLine, 2};

    static_assert(sizeof(SurfaceDepths) == sizeof(float) * k_extent.width * k_extent.height, "SurfaceDepths must match the picture that surface_depths.frag draws");

    std::unique_ptr<SurfacePicker> SurfacePicker::create(gpu::Device& device)
    {
        auto picker = std::unique_ptr<SurfacePicker>(new SurfacePicker());

        gpu::GraphicsPipelineDesc& pipeline = picker->m_pipeline;
        pipeline.vertexShader = gpu::loadShader("fullscreen.vert");
        pipeline.fragmentShader = gpu::loadShader("surface_depths.frag");
        pipeline.colorFormat = gpu::Format::R32Sfloat;
        pipeline.depthTest = false;
        pipeline.depthWrite = false;

        picker->m_readback = gpu::Buffer::create(device, {gpu::BufferUsage::Readback, nullptr, sizeof(SurfaceDepths)});

        if(pipeline.vertexShader.empty() || pipeline.fragmentShader.empty() || !picker->m_readback)
            return nullptr;

        device.preparePipeline(pipeline);
        return picker;
    }

    void SurfacePicker::addPasses(graph::RenderGraph& graph, graph::TargetHandle sceneDepth)
    {
        m_sceneDepth = sceneDepth;
        m_depths = graph.createTarget({"Surface depths", m_pipeline.colorFormat, k_extent});

        auto depthPass = std::make_unique<graph::RenderGraphPass>();
        depthPass->name = "Surface depths";
        depthPass->color = m_depths;
        depthPass->clear = gpu::ClearColor{SurfaceDepths::k_nothing, 0.0f, 0.0f, 0.0f};
        depthPass->reads = {sceneDepth};
        depthPass->execute = [this, &graph](gpu::CommandList& commands)
        {
            ++m_frame;
            collect();
            draw(commands, graph);
        };

        graph.addPass(std::move(depthPass));

        auto readbackPass = std::make_unique<graph::RenderGraphPass>();
        readbackPass->name = "Surface depths readback";
        readbackPass->execute = [this, &graph](gpu::CommandList& commands)
        {
            if(m_drawn && m_drawn->frame == m_frame)
                commands.copyToBuffer(graph.getTexture(m_depths), *m_readback);
        };

        graph.addPass(std::move(readbackPass));
    }

    void SurfacePicker::setCamera(const engine::Camera* camera)
    {
        m_camera = camera;
    }

    void SurfacePicker::request(math::Vec2 place)
    {
        m_request = place;
    }

    std::optional<SurfacePicker::Result> SurfacePicker::takeResult()
    {
        return std::exchange(m_result, std::nullopt);
    }

    void SurfacePicker::collect()
    {
        if(!m_drawn || m_frame < m_drawn->frame + gpu::CommandQueue::k_framesInFlight)
            return;

        const Drawn drawn = *std::exchange(m_drawn, std::nullopt);
        const void* mapped = m_readback->getMappedData();

        if(!mapped)
        {
            VLX_ERROR("Surface picker readback buffer is not mapped");
            return;
        }

        SurfaceDepths depths;
        std::memcpy(&depths, mapped, sizeof(depths));
        m_result = Result{drawn.place, depths.findSurface(drawn.view)};
    }

    void SurfacePicker::draw(gpu::CommandList& commands, const graph::RenderGraph& graph)
    {
        struct PushConstants
        {
            int32_t pixel[2];
            uint32_t depthTexture;
        };

        if(!m_request || m_drawn || !m_camera)
            return;

        const math::Vec2 place = *std::exchange(m_request, std::nullopt);
        const gpu::Extent2D extent = graph.getExtent(m_sceneDepth);
        const math::Mat4 rotation = math::Mat4(math::Mat3(m_camera->getViewMatrix()));

        Drawn drawn{.place = place, .frame = m_frame};
        drawn.view.clipToWorld = math::inverse(m_camera->getProjectionMatrix() * rotation);
        drawn.view.cameraPosition = m_camera->getPosition();
        drawn.view.size = {static_cast<float>(extent.width), static_cast<float>(extent.height)};
        drawn.view.pixel = glm::floor(place * drawn.view.size);
        m_drawn = drawn;

        const PushConstants push{{static_cast<int32_t>(drawn.view.pixel.x), static_cast<int32_t>(drawn.view.pixel.y)}, graph.getTextureIndex(m_sceneDepth)};
        commands.bindPipeline(m_pipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.draw(3);
    }
} //namespace vlx::editor

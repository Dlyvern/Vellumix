#include "plant_leans.hpp"

#include "vellumix/gpu/shader_file.hpp"

#include <cstddef>

namespace vlx::engine
{
    std::unique_ptr<PlantLeans> PlantLeans::create(gpu::Device& device)
    {
        auto leans = std::unique_ptr<PlantLeans>(new PlantLeans(device));
        leans->m_pipeline.shader = gpu::loadShader("plant_leans.comp");

        if(leans->m_pipeline.shader.empty())
            return nullptr;

        return leans;
    }

    void PlantLeans::preparePipelines(gpu::Device& device) const
    {
        device.preparePipeline(m_pipeline);
    }

    PlantLeans::PlantLeans(gpu::Device& device) : m_device(device)
    {

    }

    uint64_t PlantLeans::reserve(uint32_t objectCount)
    {
        if(objectCount > m_capacity)
        {
            const uint32_t capacity = objectCount + objectCount / 2;

            m_buffer = gpu::Buffer::create(m_device, {gpu::BufferUsage::Storage, nullptr, capacity * k_bytesPerObject});
            m_capacity = m_buffer ? capacity : 0;
        }

        return m_buffer ? m_buffer->getDeviceAddress() : 0;
    }

    void PlantLeans::update(gpu::CommandList& commands, const Source& source) const
    {
        struct PushConstants
        {
            Source source;
            uint64_t leans{0};
        };

        static_assert(offsetof(Source, objectCount) == 24 && offsetof(PushConstants, leans) == 32, "PushConstants must match plant_leans.comp");

        const PushConstants push{source, m_buffer->getDeviceAddress()};

        commands.transition(*m_buffer, gpu::BufferState::ComputeWrite);
        commands.bindPipeline(m_pipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.dispatch((source.objectCount + k_groupSize - 1) / k_groupSize);
        commands.transition(*m_buffer, gpu::BufferState::Read);
    }
} //namespace vlx::engine

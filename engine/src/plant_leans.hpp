#ifndef VLX_ENGINE_PLANT_LEANS_HPP
#define VLX_ENGINE_PLANT_LEANS_HPP

#include "vellumix/gpu/buffer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/pipeline.hpp"

#include <cstdint>
#include <memory>

namespace vlx::engine
{
    class PlantLeans
    {
    public:
        struct Source
        {
            uint64_t objects{0};
            uint64_t previousObjects{0};
            uint64_t wind{0};
            uint32_t objectCount{0};
            uint32_t trackedObjectCount{0};
        };

        static std::unique_ptr<PlantLeans> create(gpu::Device& device);
        void preparePipelines(gpu::Device& device) const;

        PlantLeans(const PlantLeans&) = delete;
        PlantLeans& operator=(const PlantLeans&) = delete;

        uint64_t reserve(uint32_t objectCount);
        void update(gpu::CommandList& commands, const Source& source) const;

    private:
        static constexpr uint32_t k_groupSize = 64;
        static constexpr uint64_t k_bytesPerObject = 32;

        explicit PlantLeans(gpu::Device& device);

        gpu::Device& m_device;
        gpu::ComputePipelineDesc m_pipeline;
        std::unique_ptr<gpu::Buffer> m_buffer;
        uint32_t m_capacity{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PLANT_LEANS_HPP

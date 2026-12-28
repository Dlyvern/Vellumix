#ifndef VLX_GPU_VK_COMMAND_LIST_IMPL_HPP
#define VLX_GPU_VK_COMMAND_LIST_IMPL_HPP

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/stats.hpp"
#include "texture_pool.hpp"
#include "pipeline_pool.hpp"
#include "buffer_pool.hpp"
#include "bindless_set.hpp"

#include "volk.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace vlx::gpu
{
    struct CommandList::Impl
    {
        VkCommandBuffer commandBuffer{VK_NULL_HANDLE};
        VkPipelineLayout pipelineLayout{VK_NULL_HANDLE};
        vk::TexturePool* texturePool{nullptr};
        vk::PipelinePool* pipelinePool{nullptr};
        vk::BufferPool* bufferPool{nullptr};
        vk::BindlessSet* bindlessSet{nullptr};

        enum class BoundPipeline
        {
            None,
            Graphics,
            Compute
        };

        BoundPipeline boundPipeline{BoundPipeline::None};
        bool rendering{false};

        BufferHandle frameMemory;
        std::byte* frameMemoryData{nullptr};
        uint64_t frameMemoryAddress{0};
        uint64_t frameMemoryCapacity{0};
        uint64_t frameMemoryOffset{0};

        uint32_t drawCalls{0};
        uint32_t pipelineBinds{0};

        struct ZoneRecord
        {
            std::string name;
            uint32_t depth{0};
            uint32_t beginQuery{0};
            uint32_t endQuery{0};
            uint64_t work{0};
        };

        static constexpr uint32_t k_frameBeginQuery = 0;
        static constexpr uint32_t k_frameEndQuery = 1;
        static constexpr uint32_t k_firstZoneQuery = 2;
        static constexpr uint32_t k_skippedZone = ~0u;

        VkQueryPool queryPool{VK_NULL_HANDLE};
        uint32_t queryCapacity{0};
        uint32_t queryCount{k_firstZoneQuery};
        bool zoneOverflowReported{false};

        std::vector<ZoneRecord> zones;
        uint32_t zoneCount{0};
        std::vector<uint32_t> zoneStack;
        std::vector<GpuZoneStats> finishedZones;
        float finishedFrameMs{0.0f};
        std::string labelName;

        void addBarrier(VkBuffer buffer, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess);
    };

} //namespace vlx::gpu

#endif //VLX_GPU_VK_COMMAND_LIST_IMPL_HPP
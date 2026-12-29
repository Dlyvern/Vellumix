#ifndef VLX_GPU_STATS_HPP
#define VLX_GPU_STATS_HPP

#include <cstdint>
#include <string>
#include <vector>

namespace vlx::gpu
{
    struct GpuZoneStats
    {
        std::string name;
        float ms{0.0f};
        uint32_t depth{0};
        uint64_t work{0};
    };

    struct FrameStats
    {
        bool gpuTimingAvailable{false};
        float gpuFrameMs{0.0f};
        std::vector<GpuZoneStats> gpuZones;

        uint32_t passCount{0};
        uint32_t drawCalls{0};
        uint32_t pipelineBinds{0};

        uint64_t frameMemoryUsed{0};
        uint64_t frameMemoryPeak{0};
        uint64_t frameMemoryCapacity{0};

        float fenceWaitMs{0.0f};
        float acquireWaitMs{0.0f};
        float presentWaitMs{0.0f};
    };

    struct MemoryHeapStats
    {
        uint64_t budget{0};
        uint64_t usage{0};
        uint64_t spare{0};
        uint64_t size{0};
        bool deviceLocal{false};
    };

    struct MemoryStats
    {
        std::vector<MemoryHeapStats> heaps;
        bool hasBudget{false};

        uint32_t allocationCount{0};
        uint64_t allocatedBytes{0};
        uint64_t freeingBytes{0};

        uint32_t textureCount{0};
        uint32_t bufferCount{0};
        uint32_t pipelineCount{0};
    };

} //namespace vlx::gpu

#endif //VLX_GPU_STATS_HPP

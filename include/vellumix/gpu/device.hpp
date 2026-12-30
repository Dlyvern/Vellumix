#ifndef VLX_GPU_DEVICE_HPP
#define VLX_GPU_DEVICE_HPP

#include "pipeline.hpp"
#include "stats.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace vlx::gpu
{
    struct DeviceDesc
    {
        std::string applicationName;
        bool useValidation{false};
        bool useDlss{false};
        std::string gpuName;
        std::filesystem::path savedPipelines;
    };

    class Device
    {
    public:
        static std::unique_ptr<Device> create(const DeviceDesc& desc);
        ~Device();
        Device(const Device&) = delete;
        Device& operator=(const Device&) = delete;

        void waitIdle();

        void preparePipeline(const GraphicsPipelineDesc& desc, PipelinePriority priority = PipelinePriority::Normal);
        void preparePipeline(const ComputePipelineDesc& desc, PipelinePriority priority = PipelinePriority::Normal);
        bool isPipelineReady(const GraphicsPipelineDesc& desc);
        bool isPipelineReady(const ComputePipelineDesc& desc);
        uint32_t getWaitingPipelineCount() const;
        void destroyPipelines(const Shader& shader);

        uint32_t getPipelineCoreLimit() const;
        void setPipelineCoreLimit(uint32_t limit);

        MemoryStats getMemoryStats() const;
        void reserveUploadRoom();
        uint64_t getUploadRoom() const;

        const std::string& getGpuName() const;
        const std::vector<std::string>& getGpuNames() const;

        struct Impl;
        Impl& impl() { return *m_impl; }
    private:
        explicit Device(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl{nullptr};
    };

} //namespace vlx::gpu

#endif //VLX_GPU_DEVICE_HPP
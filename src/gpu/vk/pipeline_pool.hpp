#ifndef VLX_GPU_VK_PIPELINE_POOL_HPP
#define VLX_GPU_VK_PIPELINE_POOL_HPP

#include "vellumix/core/pool.hpp"
#include "vellumix/core/work_queue.hpp"
#include "context.hpp"
#include "bindless_set.hpp"
#include "deletion_queue.hpp"
#include "pipeline_builder.hpp"
#include "pipeline_cache.hpp"

#include "vellumix/gpu/pipeline.hpp"

#include "volk.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <unordered_map>

namespace vlx::gpu::vk
{
    struct PipelineSlot
    {
        VkPipeline pipeline{VK_NULL_HANDLE};
        VkPipelineLayout layout{VK_NULL_HANDLE};
    };

    class PipelinePool : private core::Pool<PipelineSlot, PipelineHandle>
    {
    public:
        PipelinePool(Context& context, BindlessSet& bindless, DeletionQueue& deletions, const std::filesystem::path& saveFolder);
        ~PipelinePool();

        using Pool::get;
        using Pool::getCount;

        PipelineSlot* getOrCreate(const GraphicsPipelineDesc& desc);
        PipelineSlot* getOrCreate(const ComputePipelineDesc& desc);

        void prepare(const GraphicsPipelineDesc& desc, PipelinePriority priority);
        void prepare(const ComputePipelineDesc& desc, PipelinePriority priority);
        bool isReady(const GraphicsPipelineDesc& desc);
        bool isReady(const ComputePipelineDesc& desc);
        uint32_t getWaitingCount() const;

        uint32_t getCoreLimit() const;
        void setCoreLimit(uint32_t limit);

        void destroyAll(const Shader& shader);
        void saveWhenQuiet();

    private:
        using Clock = std::chrono::steady_clock;

        static constexpr std::chrono::seconds k_quietTime{2};

        struct Job
        {
            explicit Job(VkDevice device);
            ~Job();
            Job(const Job&) = delete;
            Job& operator=(const Job&) = delete;

            VkDevice device{VK_NULL_HANDLE};
            VkPipeline pipeline{VK_NULL_HANDLE};
        };

        struct Entry
        {
            PipelineHandle handle;
            std::shared_ptr<Job> job;
            core::WorkQueue::TaskPtr task;
        };

        template <typename DescT>
        using KnownPipelines = std::unordered_map<DescT, Entry>;

        template <typename DescT>
        PipelineSlot* findOrCreate(KnownPipelines<DescT>& known, const DescT& desc);

        template <typename DescT>
        void prepare(KnownPipelines<DescT>& known, const DescT& desc, PipelinePriority priority);

        template <typename DescT>
        bool isReady(KnownPipelines<DescT>& known, const DescT& desc);

        template <typename DescT>
        void destroyAll(KnownPipelines<DescT>& known, const Shader& shader);

        PipelineHandle addFinished(VkPipeline pipeline, VkPipelineLayout layout);
        void takeOver(Entry& entry, VkPipelineLayout layout);
        void destroy(Entry& entry);

        Context& m_context;
        DeletionQueue& m_deletions;
        PipelineCache m_cache;
        PipelineBuilder m_builder;
        KnownPipelines<GraphicsPipelineDesc> m_known;
        KnownPipelines<ComputePipelineDesc> m_knownCompute;
        std::atomic<uint32_t> m_waitingCount{0};
        Clock::time_point m_lastFinished;
        bool m_hasUnsaved{false};
        core::WorkQueue m_work;
    };

} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_PIPELINE_POOL_HPP

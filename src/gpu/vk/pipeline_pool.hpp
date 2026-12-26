#ifndef VLX_GPU_VK_PIPELINE_POOL_HPP
#define VLX_GPU_VK_PIPELINE_POOL_HPP

#include "vellumix/core/pool.hpp"
#include "context.hpp"
#include "bindless_set.hpp"
#include "deletion_queue.hpp"

#include "vellumix/gpu/pipeline.hpp"

#include "volk.h"

#include <utility>
#include <vector>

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
        static constexpr uint32_t k_pushConstantSize = 128;

        PipelinePool(Context& context, BindlessSet& bindless, DeletionQueue& deletions);
        ~PipelinePool();

        using Pool::get;
        using Pool::getCount;

        PipelineSlot* getOrCreate(const GraphicsPipelineDesc& desc);
        PipelineSlot* getOrCreate(const ComputePipelineDesc& desc);

        PipelineHandle create(const GraphicsPipelineDesc& desc);
        PipelineHandle create(const ComputePipelineDesc& desc);
        void destroy(PipelineHandle handle);

    private:
        Context& m_context;
        BindlessSet& m_bindless;
        DeletionQueue& m_deletions;
        std::vector<std::pair<GraphicsPipelineDesc, PipelineHandle>> m_known;
        std::vector<std::pair<ComputePipelineDesc, PipelineHandle>> m_knownCompute;
    };

} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_PIPELINE_POOL_HPP
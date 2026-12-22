#ifndef VLX_GPU_VK_PIPELINE_POOL_HPP
#define VLX_GPU_VK_PIPELINE_POOL_HPP

#include "vellumix/core/pool.hpp"
#include "context.hpp"
#include "bindless_set.hpp"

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
        explicit PipelinePool(Context& context, BindlessSet& bindless);
        ~PipelinePool();

        using Pool::get;
        using Pool::getCount;

        PipelineSlot* getOrCreate(const GraphicsPipelineDesc& desc);

        PipelineHandle create(const GraphicsPipelineDesc& desc);
        void destroy(PipelineHandle handle);

    private:
        Context& m_context;
        BindlessSet& m_bindless;
        std::vector<std::pair<GraphicsPipelineDesc, PipelineHandle>> m_known;
    };

} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_PIPELINE_POOL_HPP
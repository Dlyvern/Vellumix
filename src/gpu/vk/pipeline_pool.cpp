#include "pipeline_pool.hpp"

#include <utility>

namespace vlx::gpu::vk
{
    PipelinePool::Job::Job(VkDevice owner) : device(owner)
    {

    }

    PipelinePool::Job::~Job()
    {
        vkDestroyPipeline(device, pipeline, nullptr);
    }

    PipelinePool::PipelinePool(Context& context, BindlessSet& bindless, DeletionQueue& deletions, const std::filesystem::path& saveFolder)
        : m_context(context), m_deletions(deletions), m_cache(context, saveFolder), m_builder(context, bindless, m_cache)
    {

    }

    PipelinePool::~PipelinePool()
    {
        m_work.stop();
        m_cache.save();

        forEach([this](PipelineSlot& slot)
        {
            vkDestroyPipeline(m_context.getDevice(), slot.pipeline, nullptr);
        });
    }

    PipelineSlot* PipelinePool::getOrCreate(const GraphicsPipelineDesc& desc)
    {
        return findOrCreate(m_known, desc);
    }

    PipelineSlot* PipelinePool::getOrCreate(const ComputePipelineDesc& desc)
    {
        return findOrCreate(m_knownCompute, desc);
    }

    void PipelinePool::prepare(const GraphicsPipelineDesc& desc, PipelinePriority priority)
    {
        prepare(m_known, desc, priority);
    }

    void PipelinePool::prepare(const ComputePipelineDesc& desc, PipelinePriority priority)
    {
        prepare(m_knownCompute, desc, priority);
    }

    bool PipelinePool::isReady(const GraphicsPipelineDesc& desc)
    {
        return isReady(m_known, desc);
    }

    bool PipelinePool::isReady(const ComputePipelineDesc& desc)
    {
        return isReady(m_knownCompute, desc);
    }

    uint32_t PipelinePool::getWaitingCount() const
    {
        return m_waitingCount;
    }

    uint32_t PipelinePool::getCoreLimit() const
    {
        return m_work.getThreadLimit();
    }

    void PipelinePool::setCoreLimit(uint32_t limit)
    {
        m_work.setThreadLimit(limit);
    }

    void PipelinePool::destroyAll(const Shader& shader)
    {
        destroyAll(m_known, shader);
        destroyAll(m_knownCompute, shader);
    }

    void PipelinePool::saveWhenQuiet()
    {
        if(!m_hasUnsaved || m_waitingCount != 0 || Clock::now() - m_lastFinished < k_quietTime)
            return;

        m_hasUnsaved = false;
        m_work.add([this] { m_cache.save(); });
    }

    template <typename DescT>
    PipelineSlot* PipelinePool::findOrCreate(KnownPipelines<DescT>& known, const DescT& desc)
    {
        const auto [place, isNew] = known.try_emplace(desc);
        Entry& entry = place->second;

        if(isNew)
            entry.handle = addFinished(m_builder.create(desc), m_builder.getLayout(desc));
        else if(entry.job)
            takeOver(entry, m_builder.getLayout(desc));

        return get(entry.handle);
    }

    template <typename DescT>
    void PipelinePool::prepare(KnownPipelines<DescT>& known, const DescT& desc, PipelinePriority priority)
    {
        const auto [place, isNew] = known.try_emplace(desc);
        Entry& entry = place->second;

        if(!isNew)
        {
            if(entry.job)
                m_work.raisePriority(entry.task, static_cast<int>(priority));

            return;
        }

        ++m_waitingCount;
        m_hasUnsaved = true;
        m_lastFinished = Clock::now();
        entry.job = std::make_shared<Job>(m_context.getDevice());

        entry.task = m_work.add([this, job = entry.job, desc]
        {
            job->pipeline = m_builder.create(desc);
            --m_waitingCount;
        }, static_cast<int>(priority));
    }

    template <typename DescT>
    bool PipelinePool::isReady(KnownPipelines<DescT>& known, const DescT& desc)
    {
        const auto place = known.find(desc);

        if(place == known.end())
            return false;

        Entry& entry = place->second;

        if(!entry.job)
            return true;

        if(!entry.task->isDone())
            return false;

        takeOver(entry, m_builder.getLayout(desc));
        return true;
    }

    template <typename DescT>
    void PipelinePool::destroyAll(KnownPipelines<DescT>& known, const Shader& shader)
    {
        std::erase_if(known, [&](auto& place)
        {
            auto& [desc, entry] = place;

            if(!desc.uses(shader))
                return false;

            destroy(entry);
            return true;
        });
    }

    PipelineHandle PipelinePool::addFinished(VkPipeline pipeline, VkPipelineLayout layout)
    {
        if(!pipeline)
            return {};

        m_hasUnsaved = true;
        m_lastFinished = Clock::now();
        return add({pipeline, layout});
    }

    void PipelinePool::takeOver(Entry& entry, VkPipelineLayout layout)
    {
        m_work.finish(entry.task);
        entry.handle = addFinished(std::exchange(entry.job->pipeline, VK_NULL_HANDLE), layout);
        entry.job.reset();
        entry.task.reset();
    }

    void PipelinePool::destroy(Entry& entry)
    {
        if(entry.job && m_work.cancel(entry.task))
            --m_waitingCount;

        const PipelineSlot* slot = get(entry.handle);

        if(!slot)
            return;

        m_deletions.add([device = m_context.getDevice(), pipeline = slot->pipeline]
        {
            vkDestroyPipeline(device, pipeline, nullptr);
        });

        remove(entry.handle);
    }
} //namespace vlx::gpu::vk

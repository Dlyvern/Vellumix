#include "deletion_queue.hpp"

#include <utility>

namespace vlx::gpu::vk
{
    void DeletionQueue::add(Deletion deletion)
    {
        m_deletions.push_back(std::move(deletion));
    }

    std::vector<Deletion> DeletionQueue::take()
    {
        return std::exchange(m_deletions, {});
    }

    void DeletionQueue::run()
    {
        for(const Deletion& deletion : take())
            deletion();
    }
} //namespace vlx::gpu::vk

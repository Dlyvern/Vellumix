#ifndef VLX_GPU_VK_DELETION_QUEUE_HPP
#define VLX_GPU_VK_DELETION_QUEUE_HPP

#include <functional>
#include <vector>

namespace vlx::gpu::vk
{
    using Deletion = std::function<void()>;

    class DeletionQueue
    {
    public:
        DeletionQueue() = default;
        DeletionQueue(const DeletionQueue&) = delete;
        DeletionQueue& operator=(const DeletionQueue&) = delete;

        void add(Deletion deletion);

        std::vector<Deletion> take();
        void run();

    private:
        std::vector<Deletion> m_deletions;
    };
} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_DELETION_QUEUE_HPP

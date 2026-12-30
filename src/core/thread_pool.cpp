#include "vellumix/core/thread_pool.hpp"

#include <algorithm>

namespace vlx::core
{
    ThreadPool::ThreadPool(uint32_t threadCount)
    {
        threadCount = std::max(threadCount, 1u);
        m_threads.reserve(threadCount);

        for(uint32_t i = 0; i < threadCount; ++i)
            m_threads.emplace_back(&ThreadPool::runTasks, this);
    }

    ThreadPool::~ThreadPool()
    {
        {
            const std::lock_guard lock(m_mutex);
            m_stopping = true;
        }

        m_changed.notify_all();

        for(std::thread& thread : m_threads)
            thread.join();
    }

    uint32_t ThreadPool::getThreadCount() const
    {
        return static_cast<uint32_t>(m_threads.size());
    }

    uint32_t ThreadPool::chooseThreadCount()
    {
        constexpr uint32_t k_maxThreads = 8;

        const uint32_t cores = std::thread::hardware_concurrency();
        return std::clamp(cores, 2u, k_maxThreads + 1) - 1;
    }

    void ThreadPool::enqueue(std::function<void()> task)
    {
        {
            const std::lock_guard lock(m_mutex);
            m_tasks.push_back(std::move(task));
        }

        m_changed.notify_one();
    }

    void ThreadPool::runTasks()
    {
        while(true)
        {
            std::function<void()> task;

            {
                std::unique_lock lock(m_mutex);

                m_changed.wait(lock, [this]
                {
                    return !m_tasks.empty() || m_stopping;
                });

                if(m_tasks.empty())
                    return;

                task = std::move(m_tasks.front());
                m_tasks.pop_front();
            }

            task();
        }
    }
} //namespace vlx::core

#include "vellumix/core/thread_pool.hpp"

#include <algorithm>
#include <atomic>
#include <exception>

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

    void ThreadPool::forEach(uint32_t count, const std::function<void(uint32_t)>& task)
    {
        struct Work
        {
            std::atomic<uint32_t> next{0};
            std::atomic<uint32_t> finished{0};
            std::atomic<bool> hasFailed{false};
            std::exception_ptr error;
        };

        const auto work = std::make_shared<Work>();

        const auto run = [work, count, &task]
        {
            for(uint32_t i = work->next++; i < count; i = work->next++)
            {
                try
                {
                    task(i);
                }
                catch(...)
                {
                    if(!work->hasFailed.exchange(true))
                        work->error = std::current_exception();
                }

                if(++work->finished == count)
                    work->finished.notify_all();
            }
        };

        for(uint32_t i = 1; i < std::min(count, getThreadCount()); ++i)
            enqueue(run);

        run();

        for(uint32_t finished = work->finished; finished < count; finished = work->finished)
            work->finished.wait(finished);

        if(work->error)
            std::rethrow_exception(work->error);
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

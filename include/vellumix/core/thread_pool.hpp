#ifndef VLX_CORE_THREAD_POOL_HPP
#define VLX_CORE_THREAD_POOL_HPP

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace vlx::core
{
    class ThreadPool
    {
    public:
        explicit ThreadPool(uint32_t threadCount = chooseThreadCount());
        ~ThreadPool();
        ThreadPool(const ThreadPool&) = delete;
        ThreadPool& operator=(const ThreadPool&) = delete;

        template<typename Task>
        std::future<std::invoke_result_t<Task&>> submit(Task task)
        {
            using Result = std::invoke_result_t<Task&>;

            auto packaged = std::make_shared<std::packaged_task<Result()>>(std::move(task));
            std::future<Result> result = packaged->get_future();

            enqueue([packaged] { (*packaged)(); });
            return result;
        }

        void forEach(uint32_t count, const std::function<void(uint32_t)>& task);

        uint32_t getThreadCount() const;

        static uint32_t chooseThreadCount();

    private:
        void enqueue(std::function<void()> task);
        void runTasks();

        std::mutex m_mutex;
        std::condition_variable m_changed;
        std::deque<std::function<void()>> m_tasks;
        bool m_stopping{false};
        std::vector<std::thread> m_threads;
    };
} //namespace vlx::core

#endif //VLX_CORE_THREAD_POOL_HPP

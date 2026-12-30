#ifndef VLX_CORE_WORK_QUEUE_HPP
#define VLX_CORE_WORK_QUEUE_HPP

#include "thread_pool.hpp"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace vlx::core
{
    class WorkQueue
    {
    public:
        class Task
        {
        public:
            bool isDone() const;

        private:
            friend class WorkQueue;

            enum class State
            {
                Waiting,
                Running,
                Done,
                Cancelled
            };

            std::function<void()> m_work;
            int m_priority{0};
            std::atomic<State> m_state{State::Waiting};
        };

        using TaskPtr = std::shared_ptr<Task>;

        explicit WorkQueue(uint32_t threadLimit = ThreadPool::chooseThreadCount());
        ~WorkQueue();
        WorkQueue(const WorkQueue&) = delete;
        WorkQueue& operator=(const WorkQueue&) = delete;

        TaskPtr add(std::function<void()> work, int priority = 0);
        void raisePriority(const TaskPtr& task, int priority);
        void finish(const TaskPtr& task);
        bool cancel(const TaskPtr& task);
        void stop();

        size_t getOpenCount() const;

        uint32_t getThreadLimit() const;
        void setThreadLimit(uint32_t limit);

    private:
        void startThreads();
        void runTasks();
        void run(Task& task);
        TaskPtr takeNext();

        mutable std::mutex m_mutex;
        std::condition_variable m_changed;
        std::condition_variable m_finished;
        std::vector<TaskPtr> m_waiting;
        uint32_t m_threadLimit{1};
        uint32_t m_busyThreads{0};
        size_t m_openCount{0};
        bool m_stopping{false};
        std::vector<std::thread> m_threads;
    };
} //namespace vlx::core

#endif //VLX_CORE_WORK_QUEUE_HPP

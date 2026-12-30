#include "vellumix/core/work_queue.hpp"

#include <algorithm>
#include <utility>

namespace vlx::core
{
    bool WorkQueue::Task::isDone() const
    {
        return m_state == State::Done;
    }

    WorkQueue::WorkQueue(uint32_t threadLimit) : m_threadLimit(std::max(threadLimit, 1u))
    {

    }

    WorkQueue::~WorkQueue()
    {
        stop();
    }

    WorkQueue::TaskPtr WorkQueue::add(std::function<void()> work, int priority)
    {
        auto task = std::make_shared<Task>();
        task->m_work = std::move(work);
        task->m_priority = priority;

        {
            const std::lock_guard lock(m_mutex);

            m_waiting.push_back(task);
            ++m_openCount;
            startThreads();
        }

        m_changed.notify_one();
        return task;
    }

    void WorkQueue::raisePriority(const TaskPtr& task, int priority)
    {
        const std::lock_guard lock(m_mutex);
        task->m_priority = std::max(task->m_priority, priority);
    }

    void WorkQueue::finish(const TaskPtr& task)
    {
        {
            std::unique_lock lock(m_mutex);

            if(task->m_state != Task::State::Waiting)
            {
                m_finished.wait(lock, [&task] { return task->m_state != Task::State::Running; });
                return;
            }

            std::erase(m_waiting, task);
            task->m_state = Task::State::Running;
        }

        run(*task);
    }

    bool WorkQueue::cancel(const TaskPtr& task)
    {
        std::function<void()> work;

        const std::lock_guard lock(m_mutex);

        if(task->m_state != Task::State::Waiting)
            return false;

        std::erase(m_waiting, task);
        task->m_state = Task::State::Cancelled;
        --m_openCount;
        work = std::move(task->m_work);
        return true;
    }

    void WorkQueue::stop()
    {
        std::vector<TaskPtr> thrownAway;
        std::vector<std::thread> threads;

        {
            const std::lock_guard lock(m_mutex);

            m_stopping = true;
            thrownAway = std::exchange(m_waiting, {});
            threads = std::exchange(m_threads, {});
            m_openCount -= thrownAway.size();

            for(const TaskPtr& task : thrownAway)
                task->m_state = Task::State::Cancelled;
        }

        m_changed.notify_all();

        for(std::thread& thread : threads)
            thread.join();
    }

    size_t WorkQueue::getOpenCount() const
    {
        const std::lock_guard lock(m_mutex);
        return m_openCount;
    }

    uint32_t WorkQueue::getThreadLimit() const
    {
        const std::lock_guard lock(m_mutex);
        return m_threadLimit;
    }

    void WorkQueue::setThreadLimit(uint32_t limit)
    {
        {
            const std::lock_guard lock(m_mutex);

            m_threadLimit = std::max(limit, 1u);
            startThreads();
        }

        m_changed.notify_all();
    }

    void WorkQueue::startThreads()
    {
        const size_t wanted = std::min<size_t>(m_threadLimit, m_busyThreads + m_waiting.size());

        while(!m_stopping && m_threads.size() < wanted)
            m_threads.emplace_back(&WorkQueue::runTasks, this);
    }

    void WorkQueue::runTasks()
    {
        while(const TaskPtr task = takeNext())
        {
            run(*task);

            {
                const std::lock_guard lock(m_mutex);
                --m_busyThreads;
            }

            m_changed.notify_one();
        }
    }

    WorkQueue::TaskPtr WorkQueue::takeNext()
    {
        std::unique_lock lock(m_mutex);

        m_changed.wait(lock, [this] { return m_stopping || (!m_waiting.empty() && m_busyThreads < m_threadLimit); });

        if(m_stopping)
            return nullptr;

        const auto next = std::ranges::max_element(m_waiting, {}, [](const TaskPtr& task) { return task->m_priority; });
        const TaskPtr task = *next;

        m_waiting.erase(next);
        task->m_state = Task::State::Running;
        ++m_busyThreads;
        return task;
    }

    void WorkQueue::run(Task& task)
    {
        task.m_work();
        task.m_work = nullptr;

        {
            const std::lock_guard lock(m_mutex);

            task.m_state = Task::State::Done;
            --m_openCount;
        }

        m_finished.notify_all();
    }
} //namespace vlx::core

#include "vellumix/core/work_queue.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace vlx::tests
{
    using core::WorkQueue;

    class Gate
    {
    public:
        std::function<void()> makeWork()
        {
            return [this]
            {
                m_started.set_value();
                m_opened.get_future().wait();
            };
        }

        void waitUntilStarted() { m_started.get_future().wait(); }
        void open() { m_opened.set_value(); }

    private:
        std::promise<void> m_started;
        std::promise<void> m_opened;
    };

    TEST_CASE("Work queue: every task runs once")
    {
        std::atomic<int> count{0};
        std::vector<WorkQueue::TaskPtr> tasks;
        WorkQueue queue(4);

        for(int i = 0; i < 500; ++i)
            tasks.push_back(queue.add([&count] { ++count; }));

        for(const WorkQueue::TaskPtr& task : tasks)
            queue.finish(task);

        CHECK(count == 500);
        CHECK(queue.getOpenCount() == 0);
        CHECK(std::ranges::all_of(tasks, [](const WorkQueue::TaskPtr& task) { return task->isDone(); }));
    }

    TEST_CASE("Work queue: a task that has not started runs where somebody needs it")
    {
        Gate gate;
        std::thread::id ranOn;
        WorkQueue queue(1);

        const WorkQueue::TaskPtr blocker = queue.add(gate.makeWork());
        gate.waitUntilStarted();

        const WorkQueue::TaskPtr needed = queue.add([&ranOn] { ranOn = std::this_thread::get_id(); });
        CHECK_FALSE(needed->isDone());
        CHECK(queue.getOpenCount() == 2);

        queue.finish(needed);
        CHECK(needed->isDone());
        CHECK(ranOn == std::this_thread::get_id());
        CHECK(queue.getOpenCount() == 1);

        gate.open();
        queue.finish(blocker);
        CHECK(blocker->isDone());
        CHECK(queue.getOpenCount() == 0);
    }

    TEST_CASE("Work queue: the most important task is next, equal ones keep their order")
    {
        Gate gate;
        std::mutex mutex;
        std::vector<int> order;
        std::vector<WorkQueue::TaskPtr> tasks;
        WorkQueue queue(1);

        const auto write = [&](int number)
        {
            return [&, number]
            {
                const std::lock_guard lock(mutex);
                order.push_back(number);
            };
        };

        const WorkQueue::TaskPtr blocker = queue.add(gate.makeWork());
        gate.waitUntilStarted();

        tasks.push_back(queue.add(write(1)));
        tasks.push_back(queue.add(write(2)));
        tasks.push_back(queue.add(write(3), 1));
        tasks.push_back(queue.add(write(4)));
        queue.raisePriority(tasks[3], 1);
        queue.raisePriority(tasks[2], 0);

        gate.open();

        while(queue.getOpenCount() != 0)
            std::this_thread::yield();

        CHECK(order == std::vector<int>{3, 4, 1, 2});
    }

    TEST_CASE("Work queue: a cancelled task never runs and lets go of what it holds")
    {
        Gate gate;
        std::atomic<bool> hasRun{false};
        const auto held = std::make_shared<int>(1);
        WorkQueue queue(1);

        const WorkQueue::TaskPtr blocker = queue.add(gate.makeWork());
        gate.waitUntilStarted();

        const WorkQueue::TaskPtr task = queue.add([&hasRun, held] { hasRun = true; });
        CHECK(held.use_count() == 2);
        CHECK(queue.cancel(task));
        CHECK_FALSE(queue.cancel(task));
        CHECK_FALSE(queue.cancel(blocker));
        CHECK(held.use_count() == 1);
        CHECK(queue.getOpenCount() == 1);

        gate.open();
        queue.finish(blocker);
        queue.finish(task);
        CHECK_FALSE(hasRun);
        CHECK_FALSE(task->isDone());
    }

    TEST_CASE("Work queue: stopping waits for running tasks and throws away the rest")
    {
        Gate gate;
        std::atomic<bool> hasRun{false};
        WorkQueue queue(1);

        const WorkQueue::TaskPtr running = queue.add(gate.makeWork());
        gate.waitUntilStarted();
        const WorkQueue::TaskPtr waiting = queue.add([&hasRun] { hasRun = true; });

        std::thread stopper([&queue] { queue.stop(); });

        while(queue.getOpenCount() != 1)
            std::this_thread::yield();

        gate.open();
        stopper.join();

        CHECK(running->isDone());
        CHECK_FALSE(waiting->isDone());
        CHECK_FALSE(hasRun);
        CHECK(queue.getOpenCount() == 0);
    }

    TEST_CASE("Work queue: never more tasks at once than the limit")
    {
        std::atomic<int> running{0};
        std::atomic<int> highest{0};
        WorkQueue queue(6);

        const auto work = [&]
        {
            const int now = ++running;
            int seen = highest;

            while(now > seen && !highest.compare_exchange_weak(seen, now))
            {
            }

            std::this_thread::yield();
            --running;
        };

        for(int i = 0; i < 200; ++i)
            queue.add(work);

        while(queue.getOpenCount() != 0)
            std::this_thread::yield();

        CHECK(highest <= 6);

        highest = 0;
        queue.setThreadLimit(2);
        CHECK(queue.getThreadLimit() == 2);

        for(int i = 0; i < 200; ++i)
            queue.add(work);

        while(queue.getOpenCount() != 0)
            std::this_thread::yield();

        CHECK(highest <= 2);

        queue.setThreadLimit(0);
        CHECK(queue.getThreadLimit() == 1);
    }

    TEST_CASE("Work queue: finishing, cancelling and raising while everything runs")
    {
        for(int round = 0; round < 50; ++round)
        {
            std::atomic<int> runs{0};
            int cancelled{0};
            std::vector<WorkQueue::TaskPtr> tasks;
            WorkQueue queue(8);

            for(int i = 0; i < 120; ++i)
                tasks.push_back(queue.add([&runs] { ++runs; }, i % 3));

            for(size_t i = 0; i < tasks.size(); ++i)
            {
                if(i % 4 == 0)
                    cancelled += queue.cancel(tasks[i]) ? 1 : 0;
                else if(i % 4 == 1)
                    queue.raisePriority(tasks[i], 5);
                else if(i % 4 == 2)
                    queue.finish(tasks[i]);
                else
                    queue.setThreadLimit(1 + static_cast<uint32_t>(i) % 8);
            }

            for(const WorkQueue::TaskPtr& task : tasks)
                queue.finish(task);

            CHECK(runs + cancelled == static_cast<int>(tasks.size()));
            CHECK(queue.getOpenCount() == 0);
        }
    }
} //namespace vlx::tests

#include "precise_sleep.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

#include <thread>

namespace vlx::platform
{
    namespace
    {
        HANDLE createTimer()
        {
            HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);

            if(!timer)
                timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);

            return timer;
        }
    }

    void preciseSleep(std::chrono::nanoseconds duration)
    {
        if(duration.count() <= 0)
            return;

        static const HANDLE timer = createTimer();

        if(!timer)
        {
            std::this_thread::sleep_for(duration);
            return;
        }

        LARGE_INTEGER dueTime{};
        dueTime.QuadPart = -static_cast<LONGLONG>(duration.count() / 100);

        if(dueTime.QuadPart == 0 || !SetWaitableTimerEx(timer, &dueTime, 0, nullptr, nullptr, nullptr, 0))
            return;

        WaitForSingleObject(timer, INFINITE);
    }

} //namespace vlx::platform

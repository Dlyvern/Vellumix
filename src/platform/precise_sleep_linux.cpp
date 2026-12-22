#include "precise_sleep.hpp"

#include <cerrno>
#include <ctime>

namespace vlx::platform
{
    void preciseSleep(std::chrono::nanoseconds duration)
    {
        if(duration.count() <= 0)
            return;

        timespec request{};
        request.tv_sec = static_cast<time_t>(duration.count() / 1'000'000'000);
        request.tv_nsec = static_cast<long>(duration.count() % 1'000'000'000);

        while(clock_nanosleep(CLOCK_MONOTONIC, 0, &request, &request) == EINTR)
        {
        }
    }

} //namespace vlx::platform

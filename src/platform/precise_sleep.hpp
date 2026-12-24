#ifndef VLX_PLATFORM_PRECISE_SLEEP_HPP
#define VLX_PLATFORM_PRECISE_SLEEP_HPP

#include <chrono>

namespace vlx::platform
{
    void preciseSleep(std::chrono::nanoseconds duration);

} //namespace vlx::platform

#endif //VLX_PLATFORM_PRECISE_SLEEP_HPP

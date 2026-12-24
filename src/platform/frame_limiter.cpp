#include "vellumix/platform/frame_limiter.hpp"

#include "precise_sleep.hpp"

#include <algorithm>

namespace vlx::platform
{
    void FrameLimiter::setMaxFps(float maxFps)
    {
        m_maxFps = std::max(maxFps, 0.0f);
    }

    float FrameLimiter::getMaxFps() const
    {
        return m_maxFps;
    }

    void FrameLimiter::wait()
    {
        const auto now = Clock::now();

        if(m_maxFps <= 0.0f || !m_started)
        {
            m_last = now;
            m_started = true;
            return;
        }

        const auto period = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / m_maxFps));
        const auto target = m_last + period;

        if(now < target)
            preciseSleep(target - now);

        const auto after = Clock::now();
        m_last = after - target > period ? after : target;
    }

} //namespace vlx::platform

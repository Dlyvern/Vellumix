#ifndef VLX_PLATFORM_FRAME_LIMITER_HPP
#define VLX_PLATFORM_FRAME_LIMITER_HPP

#include <chrono>

namespace vlx::platform
{
    class FrameLimiter
    {
    public:
        void setMaxFps(float maxFps);
        float getMaxFps() const;

        void wait();

    private:
        using Clock = std::chrono::steady_clock;

        float m_maxFps{0.0f};
        Clock::time_point m_last;
        bool m_started{false};
    };

} //namespace vlx::platform

#endif //VLX_PLATFORM_FRAME_LIMITER_HPP

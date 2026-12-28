#ifndef VLX_PLATFORM_LOCAL_CLOCK_HPP
#define VLX_PLATFORM_LOCAL_CLOCK_HPP

#include "text_buffer.hpp"

#include <chrono>
#include <string_view>

namespace vlx::platform
{
    class LocalClock
    {
    public:
        using Time = std::chrono::system_clock::time_point;

        void setUtcOffset(std::chrono::seconds offset);

        void appendDate(TextBuffer& out, Time time) const;
        void appendTime(TextBuffer& out, Time time, std::string_view separator = ":") const;
        void appendMilliseconds(TextBuffer& out, Time time) const;

    private:
        std::chrono::seconds m_offset{0};
    };
} //namespace vlx::platform

#endif //VLX_PLATFORM_LOCAL_CLOCK_HPP

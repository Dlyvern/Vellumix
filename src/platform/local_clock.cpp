#include "local_clock.hpp"

namespace vlx::platform
{
    void LocalClock::setUtcOffset(std::chrono::seconds offset)
    {
        m_offset = offset;
    }

    void LocalClock::appendDate(TextBuffer& out, Time time) const
    {
        const std::chrono::year_month_day date(std::chrono::floor<std::chrono::days>(time + m_offset));

        out.appendNumber(static_cast<uint64_t>(static_cast<int>(date.year())), 4).append("-");
        out.appendNumber(static_cast<unsigned>(date.month()), 2).append("-");
        out.appendNumber(static_cast<unsigned>(date.day()), 2);
    }

    void LocalClock::appendTime(TextBuffer& out, Time time, std::string_view separator) const
    {
        const Time local = time + m_offset;
        const std::chrono::hh_mm_ss clock(std::chrono::floor<std::chrono::seconds>(local - std::chrono::floor<std::chrono::days>(local)));

        out.appendNumber(static_cast<uint64_t>(clock.hours().count()), 2).append(separator);
        out.appendNumber(static_cast<uint64_t>(clock.minutes().count()), 2).append(separator);
        out.appendNumber(static_cast<uint64_t>(clock.seconds().count()), 2);
    }

    void LocalClock::appendMilliseconds(TextBuffer& out, Time time) const
    {
        const auto milliseconds = std::chrono::floor<std::chrono::milliseconds>(time - std::chrono::floor<std::chrono::seconds>(time));

        out.append(".").appendNumber(static_cast<uint64_t>(milliseconds.count()), 3);
    }
} //namespace vlx::platform

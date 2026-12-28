#ifndef VLX_CORE_LOG_RECEIVER_HPP
#define VLX_CORE_LOG_RECEIVER_HPP

#include "vellumix/core/log.hpp"

#include <chrono>
#include <functional>
#include <string_view>

namespace vlx::core
{
    struct LogMessage
    {
        std::chrono::system_clock::time_point time;
        LogLevel level{LogLevel::Trace};
        std::string_view text;
    };

    std::string_view getLogLevelName(LogLevel level);

    class LogReceiver
    {
    public:
        using Function = std::function<void(const LogMessage& message)>;

        explicit LogReceiver(Function function);
        ~LogReceiver();
        LogReceiver(const LogReceiver&) = delete;
        LogReceiver& operator=(const LogReceiver&) = delete;

    private:
        friend void logMessage(LogLevel level, std::string_view message);

        Function m_function;
    };
} //namespace vlx::core

#endif //VLX_CORE_LOG_RECEIVER_HPP

#ifndef VLX_CORE_LOG_HPP
#define VLX_CORE_LOG_HPP

#include <format>
#include <functional>
#include <string_view>
#include <utility>

namespace vlx::core
{
    enum class LogLevel
    {
        Trace,
        Info,
        Warn,
        Error
    };

    using LogSink = std::function<void(LogLevel level, std::string_view message)>;

    void setLogSink(LogSink sink);

    void logMessage(LogLevel level, std::string_view message);

    template <typename... Args>
    void log(LogLevel level, std::format_string<Args...> format, Args&&... args)
    {
        logMessage(level, std::format(format, std::forward<Args>(args)...));
    }
} //namespace vlx::core

#define VLX_TRACE(...) ::vlx::core::log(::vlx::core::LogLevel::Trace, __VA_ARGS__)
#define VLX_INFO(...)  ::vlx::core::log(::vlx::core::LogLevel::Info,  __VA_ARGS__)
#define VLX_WARN(...)  ::vlx::core::log(::vlx::core::LogLevel::Warn,  __VA_ARGS__)
#define VLX_ERROR(...) ::vlx::core::log(::vlx::core::LogLevel::Error, __VA_ARGS__)

#endif //VLX_CORE_LOG_HPP
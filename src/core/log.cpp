#include "vellumix/core/log.hpp"
#include "vellumix/core/log_receiver.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#   ifndef NOMINMAX
#       define NOMINMAX
#   endif
#   ifndef WIN32_LEAN_AND_MEAN
#       define WIN32_LEAN_AND_MEAN
#   endif
#   include <windows.h>
#else
#   include <unistd.h>
#endif

namespace vlx::core
{
    namespace
    {
        std::mutex g_mutex;
        std::vector<LogReceiver*> g_receivers;
        std::atomic<bool> g_logsToStderr{true};
        thread_local bool t_isDelivering = false;

        bool detectColourSupport()
        {
#ifdef _WIN32
            const HANDLE handle = GetStdHandle(STD_ERROR_HANDLE);
            DWORD mode{0};

            if (handle == INVALID_HANDLE_VALUE || !GetConsoleMode(handle, &mode))
                return false;

            return SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
#else
            return isatty(fileno(stderr)) != 0;
#endif
        }

        const char* levelColour(LogLevel level)
        {
            switch (level)
            {
                case LogLevel::Trace: return "\x1b[90m";
                case LogLevel::Info:  return "\x1b[32m";
                case LogLevel::Warn:  return "\x1b[33m";
                case LogLevel::Error: return "\x1b[31m";
            }

            return "";
        }

        void writeToStderr(LogLevel level, std::string_view message)
        {
            if (!g_logsToStderr)
                return;

            static const bool useColour = detectColourSupport();

            const char* const name = getLogLevelName(level).data();
            const int length = static_cast<int>(message.size());

            if (!useColour)
            {
                std::fprintf(stderr, "[%s] %.*s\n", name, length, message.data());
                return;
            }

            const char* const reset = "\x1b[0m";

            if (level == LogLevel::Warn || level == LogLevel::Error)
                std::fprintf(stderr, "%s[%s] %.*s%s\n", levelColour(level), name, length, message.data(), reset);
            else
                std::fprintf(stderr, "%s[%s]%s %.*s\n", levelColour(level), name, reset, length, message.data());
        }
    }

    std::string_view getLogLevelName(LogLevel level)
    {
        switch (level)
        {
            case LogLevel::Trace: return "trace";
            case LogLevel::Info: return "info";
            case LogLevel::Warn: return "warn";
            case LogLevel::Error: return "error";
        }

        return "?????";
    }

    LogReceiver::LogReceiver(Function function) : m_function(std::move(function))
    {
        std::lock_guard lock(g_mutex);
        g_receivers.push_back(this);
    }

    LogReceiver::~LogReceiver()
    {
        std::lock_guard lock(g_mutex);
        std::erase(g_receivers, this);
    }

    void setLogToStderr(bool enabled)
    {
        g_logsToStderr = enabled;
    }

    void logMessage(LogLevel level, std::string_view message)
    {
        struct PrintedMessage
        {
            LogLevel level{LogLevel::Trace};
            size_t hash{0};
            std::chrono::steady_clock::time_point time;
            uint32_t skipped{0};
        };

        constexpr size_t k_rememberedMessages = 64;
        constexpr std::chrono::seconds k_repeatInterval{5};

        static std::array<PrintedMessage, k_rememberedMessages> printedMessages;

        if (t_isDelivering)
        {
            writeToStderr(level, message);
            return;
        }

        std::lock_guard lock(g_mutex);
        std::string messageWithCount;

        if (level == LogLevel::Warn || level == LogLevel::Error)
        {
            const size_t hash = std::hash<std::string_view>{}(message);
            const auto now = std::chrono::steady_clock::now();

            PrintedMessage& printed = printedMessages[hash % k_rememberedMessages];
            const bool isRepeated = printed.level == level && printed.hash == hash;

            if (isRepeated && now - printed.time < k_repeatInterval)
            {
                ++printed.skipped;
                return;
            }

            if (isRepeated && printed.skipped > 0)
            {
                messageWithCount = std::format("{} (repeated {} {})", message, printed.skipped, printed.skipped == 1 ? "time" : "times");
                message = messageWithCount;
            }

            printed = {level, hash, now, 0};
        }

        writeToStderr(level, message);

        const LogMessage delivered{std::chrono::system_clock::now(), level, message};

        t_isDelivering = true;

        for (LogReceiver* receiver : g_receivers)
            receiver->m_function(delivered);

        t_isDelivering = false;
    }
} //namespace vlx::core

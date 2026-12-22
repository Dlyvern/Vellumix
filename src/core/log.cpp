#include "vellumix/core/log.hpp"

#include <cstdio>
#include <mutex>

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
        LogSink g_sink;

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

        const char* levelName(LogLevel level)
        {
            switch (level)
            {
                case LogLevel::Trace: return "trace";
                case LogLevel::Info:  return "info ";
                case LogLevel::Warn:  return "warn ";
                case LogLevel::Error: return "error";
            }

            return "?????";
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

        void defaultSink(LogLevel level, std::string_view message)
        {
            static const bool useColour = detectColourSupport();

            const int length = static_cast<int>(message.size());

            if (!useColour)
            {
                std::fprintf(stderr, "[%s] %.*s\n", levelName(level), length, message.data());
                return;
            }

            const char* const reset = "\x1b[0m";

            if (level == LogLevel::Warn || level == LogLevel::Error)
                std::fprintf(stderr, "%s[%s] %.*s%s\n", levelColour(level), levelName(level), length, message.data(), reset);
            else
                std::fprintf(stderr, "%s[%s]%s %.*s\n", levelColour(level), levelName(level), reset, length, message.data());
        }
    }

    void setLogSink(LogSink sink)
    {
        std::lock_guard lock(g_mutex);
        g_sink = std::move(sink);
    }

    void logMessage(LogLevel level, std::string_view message)
    {
      // TODO check if msg is repeated and log it only once
      std::lock_guard lock(g_mutex);

      if (g_sink)
        g_sink(level, message);
      else
        defaultSink(level, message);
    }
} //namespace vlx::core

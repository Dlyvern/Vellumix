#ifndef VLX_PLATFORM_CRASH_HANDLER_HPP
#define VLX_PLATFORM_CRASH_HANDLER_HPP

#include "crash_report.hpp"
#include "log_file.hpp"

#include <filesystem>
#include <memory>
#include <string_view>

namespace vlx::platform
{
    class CrashHandler
    {
    public:
        static std::unique_ptr<CrashHandler> install(const CrashReport& report, LogFile& log, const std::filesystem::path& reportFile, const std::filesystem::path& dumpFile);

        virtual ~CrashHandler() = default;
        CrashHandler(const CrashHandler&) = delete;
        CrashHandler& operator=(const CrashHandler&) = delete;

        [[noreturn]] virtual void crash(std::string_view what) = 0;

    protected:
        CrashHandler() = default;
    };
} //namespace vlx::platform

#endif //VLX_PLATFORM_CRASH_HANDLER_HPP

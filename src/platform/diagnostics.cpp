#include "vellumix/platform/diagnostics.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/log_receiver.hpp"
#include "vellumix/core/path.hpp"

#include "crash_handler.hpp"
#include "crash_report.hpp"
#include "log_file.hpp"
#include "system_info.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <optional>
#include <system_error>
#include <vector>

namespace vlx::platform
{
    struct Diagnostics::Impl
    {
        static CrashReport report;
        static std::atomic<CrashHandler*> currentHandler;
        static std::atomic<LogFile*> currentLog;

        std::filesystem::path logPath;
        LogFile log{report};
        std::optional<core::LogReceiver> receiver;
        std::unique_ptr<CrashHandler> crashHandler;

        static std::string makeFileName();
        static bool isOwnFile(const std::filesystem::path& path);
        static void removeOldFiles(const DiagnosticsDesc& desc);
    };

    CrashReport Diagnostics::Impl::report;
    std::atomic<CrashHandler*> Diagnostics::Impl::currentHandler{nullptr};
    std::atomic<LogFile*> Diagnostics::Impl::currentLog{nullptr};

    std::unique_ptr<Diagnostics> Diagnostics::start(const DiagnosticsDesc& desc)
    {
        if(Impl::currentLog)
        {
            VLX_ERROR("Diagnostics are already running");
            return nullptr;
        }

        if(desc.directory.empty())
        {
            VLX_ERROR("There is no folder for the log file, there will be no log and no crash report");
            return nullptr;
        }

        std::error_code error;
        std::filesystem::create_directories(desc.directory, error);

        Impl::report.start(desc.program, desc.version);

        auto impl = std::make_unique<Impl>();
        const std::filesystem::path file = desc.directory / Impl::makeFileName();

        impl->logPath = file;
        impl->logPath += ".log";

        if(!impl->log.create(impl->logPath))
        {
            VLX_ERROR("Failed to write the log file {}, there will be no log and no crash report", core::toUtf8(impl->logPath));
            return nullptr;
        }

        impl->receiver.emplace([&log = impl->log](const core::LogMessage& message)
        {
            Impl::report.addMessage(message);
            log.write(message);
        });

        std::filesystem::path reportFile = file;
        std::filesystem::path dumpFile = file;
        reportFile += ".txt";
        dumpFile += ".dmp";

        impl->crashHandler = CrashHandler::install(Impl::report, impl->log, reportFile, dumpFile);

        Impl::currentLog = &impl->log;
        Impl::currentHandler = impl->crashHandler.get();
        Impl::removeOldFiles(desc);

        return std::unique_ptr<Diagnostics>(new Diagnostics(std::move(impl)));
    }

    Diagnostics::Diagnostics(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }

    Diagnostics::~Diagnostics()
    {
        Impl::currentHandler = nullptr;
        Impl::currentLog = nullptr;

        m_impl->receiver.reset();
        m_impl->log.write({std::chrono::system_clock::now(), core::LogLevel::Info, "Closed normally"});
    }

    const std::filesystem::path& Diagnostics::getLogFile() const
    {
        return m_impl->logPath;
    }

    void Diagnostics::setLine(std::string_view name, std::string_view value)
    {
        Impl::report.setLine(name, value);
    }

    void Diagnostics::removeLine(std::string_view name)
    {
        Impl::report.removeLine(name);
    }

    void Diagnostics::setGraphicsCard(std::string_view name, std::string_view driver)
    {
        Impl::report.setGraphicsCard(name, driver);

        if(LogFile* const log = Impl::currentLog)
            log->updateGraphicsCard();
    }

    void Diagnostics::crash(std::string_view what)
    {
        VLX_ERROR("{}", what);

        if(CrashHandler* const handler = Impl::currentHandler)
            handler->crash(what);

        std::abort();
    }

    std::string Diagnostics::Impl::makeFileName()
    {
        std::array<char, 64> storage;
        TextBuffer name(storage);

        report.getClock().appendDate(name, report.getStartTime());
        name.append("_");
        report.getClock().appendTime(name, report.getStartTime(), "-");
        name.append("_").appendNumber(getProcessId());

        return std::string(name.getText());
    }

    bool Diagnostics::Impl::isOwnFile(const std::filesystem::path& path)
    {
        constexpr std::string_view k_pattern = "0000-00-00_00-00-00_0";
        const std::string name = core::toUtf8(path.stem());

        if(name.size() < k_pattern.size())
            return false;

        for(size_t i = 0; i < name.size(); ++i)
        {
            const char expected = i < k_pattern.size() ? k_pattern[i] : '0';
            const bool isDigit = name[i] >= '0' && name[i] <= '9';

            if(expected == '0' ? !isDigit : name[i] != expected)
                return false;
        }

        return true;
    }

    void Diagnostics::Impl::removeOldFiles(const DiagnosticsDesc& desc)
    {
        std::vector<std::filesystem::path> logs;
        std::vector<std::filesystem::path> reports;
        std::error_code error;

        for(std::filesystem::directory_iterator entry(desc.directory, error); !error && entry != std::filesystem::directory_iterator(); entry.increment(error))
        {
            std::error_code fileError;

            if(!entry->is_regular_file(fileError) || !isOwnFile(entry->path()))
                continue;

            const std::filesystem::path extension = entry->path().extension();

            if(extension == ".log")
                logs.push_back(entry->path());
            else if(extension == ".dmp" || (extension == ".txt" && entry->file_size(fileError) > 0))
                reports.push_back(std::filesystem::path(entry->path()).replace_extension());
        }

        std::ranges::sort(logs, std::greater{});
        std::ranges::sort(reports, std::greater{});
        reports.erase(std::unique(reports.begin(), reports.end()), reports.end());

        for(size_t i = desc.keptLogs; i < logs.size(); ++i)
            std::filesystem::remove(logs[i], error);

        for(size_t i = desc.keptReports; i < reports.size(); ++i)
            for(const char* const extension : {".txt", ".dmp"})
                std::filesystem::remove(std::filesystem::path(reports[i]).replace_extension(extension), error);
    }
} //namespace vlx::platform

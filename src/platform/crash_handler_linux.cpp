#include "crash_handler.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include "system_info.hpp"

#include <cxxabi.h>
#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <string>
#include <typeinfo>

namespace vlx::platform
{
    class LinuxCrashHandler final : public CrashHandler
    {
    public:
        LinuxCrashHandler(const CrashReport& report, LogFile& log, const std::filesystem::path& reportFile);
        ~LinuxCrashHandler() override;

        bool start();
        [[noreturn]] void crash(std::string_view what) override;

    private:
        static constexpr std::array<int, 5> k_signals{SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL};
        static constexpr unsigned int k_maxWait = 30;
        static constexpr size_t k_maxAddresses = 128;
        static constexpr size_t k_ownFrames = 2;
        static constexpr uint64_t k_nullRange = 64 * 1024;

        static void onSignal(int signal, siginfo_t* info, void* context);
        [[noreturn]] static void onTerminate();

        void handle(int signal, const siginfo_t& info, uint64_t faultAddress);
        void describe(int signal, const siginfo_t& info);
        void readFrames(int signal, uint64_t faultAddress);
        void readNames();
        void writeReport();
        void announce();

        static uint64_t findFault(const ucontext_t& context);
        static bool isRuntime(void* address);

        static LinuxCrashHandler* s_current;

        const CrashReport& m_report;
        LogFile& m_log;

        const std::filesystem::path m_reportFile;
        const std::string m_reportName;
        const std::string m_errorLine;

        std::array<struct sigaction, k_signals.size()> m_previous{};
        std::terminate_handler m_previousTerminate{nullptr};
        stack_t m_previousStack{};

        std::atomic_flag m_crashed;
        std::atomic<bool> m_reported{false};
        FixedText<640> m_what;

        Crash m_crash;
        std::array<char, 96 * 1024> m_textStorage{};
        TextBuffer m_text{m_textStorage};
        std::array<std::byte, 64 * 1024> m_signalStack{};
    };

    LinuxCrashHandler* LinuxCrashHandler::s_current = nullptr;

    std::unique_ptr<CrashHandler> CrashHandler::install(const CrashReport& report, LogFile& log, const std::filesystem::path& reportFile, const std::filesystem::path&)
    {
        auto handler = std::make_unique<LinuxCrashHandler>(report, log, reportFile);

        if(!handler->start())
            return nullptr;

        return handler;
    }

    LinuxCrashHandler::LinuxCrashHandler(const CrashReport& report, LogFile& log, const std::filesystem::path& reportFile)
        : m_report(report), m_log(log), m_reportFile(reportFile), m_reportName(core::toUtf8(reportFile.filename())),
          m_errorLine("[error] The program crashed. Report: " + core::toUtf8(reportFile) + "\n")
    {

    }

    LinuxCrashHandler::~LinuxCrashHandler()
    {
        if(s_current != this)
            return;

        for(size_t i = 0; i < k_signals.size(); ++i)
            sigaction(k_signals[i], &m_previous[i], nullptr);

        std::set_terminate(m_previousTerminate);
        sigaltstack(&m_previousStack, nullptr);
        s_current = nullptr;
    }

    bool LinuxCrashHandler::start()
    {
        if(s_current)
            return false;

        void* address{nullptr};
        backtrace(&address, 1);

        stack_t stack{};
        stack.ss_sp = m_signalStack.data();
        stack.ss_size = m_signalStack.size();

        if(sigaltstack(&stack, &m_previousStack) != 0)
        {
            VLX_ERROR("Failed to prepare the crash report, error {}", errno);
            return false;
        }

        s_current = this;

        struct sigaction action{};
        action.sa_sigaction = &LinuxCrashHandler::onSignal;
        action.sa_flags = SA_SIGINFO | SA_ONSTACK;
        sigemptyset(&action.sa_mask);

        for(size_t i = 0; i < k_signals.size(); ++i)
            sigaction(k_signals[i], &action, &m_previous[i]);

        m_previousTerminate = std::set_terminate(&LinuxCrashHandler::onTerminate);
        return true;
    }

    __attribute__((noinline)) void LinuxCrashHandler::crash(std::string_view what)
    {
        m_what.set(what);
        m_reported = true;
        std::abort();
    }

    void LinuxCrashHandler::onSignal(int signal, siginfo_t* info, void* context)
    {
        s_current->handle(signal, *info, findFault(*static_cast<const ucontext_t*>(context)));
    }

    void LinuxCrashHandler::onTerminate()
    {
        std::array<char, 640> storage;
        TextBuffer what(storage);

        if(const std::type_info* const type = abi::__cxa_current_exception_type())
        {
            what.append("Nobody caught an exception: ");

            int status{0};
            char* const name = abi::__cxa_demangle(type->name(), nullptr, nullptr, &status);
            what.append(status == 0 && name ? name : type->name());

            try
            {
                throw;
            }
            catch(const std::exception& exception)
            {
                what.append(", \"").append(exception.what()).append("\"");
            }
            catch(...)
            {

            }

            what.append(".");
        }
        else
            what.append("The program stopped itself (std::terminate).");

        s_current->m_what.set(what.getText());
        std::abort();
    }

    void LinuxCrashHandler::handle(int signal, const siginfo_t& info, uint64_t faultAddress)
    {
        if(m_crashed.test_and_set())
        {
            if(getThreadId() == m_crash.thread)
                _exit(EXIT_FAILURE);

            while(true)
                pause();
        }

        ::signal(SIGALRM, SIG_DFL);
        alarm(k_maxWait);

        m_crash.time = std::chrono::system_clock::now();
        m_crash.thread = getThreadId();

        describe(signal, info);
        readFrames(signal, faultAddress);
        writeReport();
        announce();

        readNames();
        writeReport();

        struct sigaction action{};
        action.sa_handler = SIG_DFL;
        sigaction(signal, &action, nullptr);

        sigset_t signals;
        sigemptyset(&signals);
        sigaddset(&signals, signal);
        sigprocmask(SIG_UNBLOCK, &signals, nullptr);

        raise(signal);
        _exit(EXIT_FAILURE);
    }

    void LinuxCrashHandler::describe(int signal, const siginfo_t& info)
    {
        std::array<char, 640> storage;
        TextBuffer what(storage);

        const uint64_t address = reinterpret_cast<uint64_t>(info.si_addr);

        switch(signal)
        {
            case SIGSEGV:
            case SIGBUS:
                what.append(address < k_nullRange ? "A null pointer was used: the program used address " : "The program used address ");
                what.appendHex(address).append(address < k_nullRange ? "." : ", which it must not use.");
                break;

            case SIGFPE:
                what.append("A whole number was divided by zero.");
                break;

            case SIGILL:
                what.append("The processor was told to run something that is no valid code.");
                break;

            default:
                what.append(m_what.isEmpty() ? "The program stopped itself (abort)." : m_what.get());
                break;
        }

        m_crash.what.set(what.getText());
    }

    void LinuxCrashHandler::readFrames(int signal, uint64_t faultAddress)
    {
        std::array<void*, k_maxAddresses> addresses{};
        const size_t count = static_cast<size_t>(std::max(backtrace(addresses.data(), static_cast<int>(addresses.size())), 0));

        size_t first = 0;

        while(first < count && reinterpret_cast<uint64_t>(addresses[first]) != faultAddress)
            ++first;

        if(first == count)
            first = 0;

        if(signal == SIGABRT)
        {
            while(first < count && isRuntime(addresses[first]))
                ++first;

            if(m_reported)
                first += k_ownFrames;

            if(first >= count)
                first = 0;
        }

        m_crash.frameCount = std::min(count - first, Crash::k_maxFrames);

        for(size_t i = 0; i < m_crash.frameCount; ++i)
        {
            void* const address = addresses[first + i];

            CrashFrame& frame = m_crash.frames[i];
            frame.address = reinterpret_cast<uint64_t>(address);

            Dl_info info{};

            if(dladdr(address, &info) == 0 || !info.dli_fname)
                continue;

            const std::string_view file = info.dli_fname;
            frame.module.set(file.substr(file.rfind('/') + 1));
            frame.moduleOffset = frame.address - reinterpret_cast<uint64_t>(info.dli_fbase);

            if(info.dli_sname)
                frame.function.set(info.dli_sname);
        }
    }

    void LinuxCrashHandler::readNames()
    {
        for(size_t i = 0; i < m_crash.frameCount; ++i)
        {
            Dl_info info{};

            if(dladdr(reinterpret_cast<void*>(m_crash.frames[i].address), &info) == 0 || !info.dli_sname)
                continue;

            int status{0};
            char* const name = abi::__cxa_demangle(info.dli_sname, nullptr, nullptr, &status);

            if(status == 0 && name)
                m_crash.frames[i].function.set(name);
        }
    }

    void LinuxCrashHandler::writeReport()
    {
        const int file = open(m_reportFile.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);

        if(file < 0)
            return;

        m_text.clear();
        m_report.write(m_crash, m_text);

        std::string_view text = m_text.getText();

        while(!text.empty())
        {
            const ssize_t written = ::write(file, text.data(), text.size());

            if(written <= 0)
                break;

            text.remove_prefix(static_cast<size_t>(written));
        }

        close(file);
    }

    void LinuxCrashHandler::announce()
    {
        m_text.clear();
        m_report.appendMessageStart(m_text, m_crash.time, core::LogLevel::Error);
        m_text.append("The program crashed, see ").append(m_reportName).append("\n");
        m_log.append(m_text.getText());

        [[maybe_unused]] const ssize_t written = ::write(STDERR_FILENO, m_errorLine.data(), m_errorLine.size());
    }

    uint64_t LinuxCrashHandler::findFault(const ucontext_t& context)
    {
#if defined(__x86_64__)
        return static_cast<uint64_t>(context.uc_mcontext.gregs[REG_RIP]);
#elif defined(__aarch64__)
        return context.uc_mcontext.pc;
#else
        return 0;
#endif
    }

    bool LinuxCrashHandler::isRuntime(void* address)
    {
        Dl_info info{};

        if(dladdr(address, &info) == 0 || !info.dli_fname)
            return false;

        const std::string_view file = info.dli_fname;
        const std::string_view name = file.substr(file.rfind('/') + 1);

        return name.starts_with("libc.") || name.starts_with("libc-") || name.starts_with("libstdc++") || name.starts_with("libgcc") || name.starts_with("libpthread");
    }
} //namespace vlx::platform

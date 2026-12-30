#include "crash_handler.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/platform/process.hpp"

#include "system_info.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <dbghelp.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <string>
#include <string_view>

extern "C" void** __cdecl __current_exception();

namespace vlx::platform
{
    class Win32CrashHandler final : public CrashHandler
    {
    public:
        Win32CrashHandler(const CrashReport& report, LogFile& log, const std::filesystem::path& reportFile, const std::filesystem::path& dumpFile);
        ~Win32CrashHandler() override;

        bool start(const std::filesystem::path& reportFile);
        [[noreturn]] void crash(std::string_view what) override;

    private:
        static constexpr DWORD k_maxWait = 30'000;
        static constexpr DWORD k_cppException = 0xE06D7363;
        static constexpr UINT k_exitCode = 3;
        static constexpr ULONG k_stackReserve = 32 * 1024;
        static constexpr uint64_t k_nullRange = 64 * 1024;
        static constexpr size_t k_maxAddresses = 128;
        static constexpr size_t k_maxSymbolName = 512;

        enum class Cause
        {
            Fault,
            Abort,
            BadArgument,
            PureCall,
            Reported
        };

        struct Request
        {
            Cause cause{Cause::Fault};
            EXCEPTION_RECORD* record{nullptr};
            CONTEXT* context{nullptr};
            const EXCEPTION_RECORD* thrown{nullptr};
            std::string_view what;
            DWORD thread{0};
            UINT exitCode{k_exitCode};
        };

        struct ThrowInfo;
        struct CatchableTypes;
        struct CatchableType;
        struct TypeDescriptor;

        static LONG WINAPI onFault(EXCEPTION_POINTERS* pointers);
        static void __cdecl onAbort(int signal);
        static void __cdecl onBadArgument(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, uintptr_t);
        static void __cdecl onPureCall();
        static DWORD WINAPI runThread(void* handler);

        [[noreturn]] static void end(UINT exitCode);
        [[noreturn]] void stop(Cause cause, CONTEXT& context, std::string_view what);
        [[noreturn]] void handle(const Request& request);
        void run();

        void describe(const Request& request);
        void readFrames(const Request& request);
        void findSymbolDirectories();
        void addSymbolDirectory(std::wstring_view directory);
        void readNames();
        void addNamedFrame(uint64_t address, DWORD inlineContext);
        void writeReport();
        void announce();
        void writeDump(const Request& request);

        static size_t walkStack(CONTEXT context, uint64_t* addresses, size_t capacity);
        static void describeFault(const EXCEPTION_RECORD& record, TextBuffer& out);
        static bool describeException(const EXCEPTION_RECORD& record, TextBuffer& out);
        static void appendTypeName(std::string_view name, TextBuffer& out);
        static const char* readModuleName(const std::byte* image);
        static bool isInFunction(uint64_t address, uint64_t function);

        std::string_view findModule(uint64_t address, uint64_t& offset) const;
        bool isRuntime(uint64_t address) const;
        bool hasSymbols(uint64_t address) const;

        template<size_t Capacity>
        static void setWide(FixedText<Capacity>& out, const wchar_t* text)
        {
            std::array<char, 2048> utf8;
            const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8.data(), static_cast<int>(utf8.size()), nullptr, nullptr);
            out.set({utf8.data(), size > 0 ? static_cast<size_t>(size - 1) : 0});
        }

        static Win32CrashHandler* s_current;

        const CrashReport& m_report;
        LogFile& m_log;

        const std::filesystem::path m_dumpFile;
        const std::filesystem::path m_executableDirectory;
        const std::string m_dumpName;
        const std::string m_reportName;
        const std::string m_errorLine;
        const std::string m_executableName;
        const std::string m_symbolName;
        const std::byte* const m_executable{reinterpret_cast<const std::byte*>(GetModuleHandleW(nullptr))};

        HANDLE m_reportFile{INVALID_HANDLE_VALUE};
        HANDLE m_wake{nullptr};
        HANDLE m_thread{nullptr};
        DWORD m_threadId{0};

        LPTOP_LEVEL_EXCEPTION_FILTER m_previousFilter{nullptr};
        _invalid_parameter_handler m_previousBadArgument{nullptr};
        _purecall_handler m_previousPureCall{nullptr};
        void(__cdecl* m_previousAbort)(int){SIG_DFL};
        unsigned int m_previousAbortBehavior{0};

        std::atomic<const Request*> m_request{nullptr};

        Crash m_crash;
        std::array<uint64_t, Crash::k_maxFrames> m_addresses{};
        size_t m_addressCount{0};
        bool m_startsAtFault{false};

        std::array<wchar_t, 8 * 1024> m_symbolDirectories{};
        size_t m_symbolDirectoriesSize{0};

        std::array<char, 96 * 1024> m_textStorage{};
        TextBuffer m_text{m_textStorage};
        alignas(SYMBOL_INFOW) std::array<std::byte, sizeof(SYMBOL_INFOW) + k_maxSymbolName * sizeof(wchar_t)> m_symbolStorage{};
    };

    struct Win32CrashHandler::ThrowInfo
    {
        uint32_t attributes;
        int32_t destructor;
        int32_t forwardCompatible;
        int32_t catchableTypes;
    };

    struct Win32CrashHandler::CatchableTypes
    {
        int32_t count;
        int32_t types[1];
    };

    struct Win32CrashHandler::CatchableType
    {
        uint32_t properties;
        int32_t type;
        int32_t objectOffset;
        int32_t virtualBase;
        int32_t virtualOffset;
    };

    struct Win32CrashHandler::TypeDescriptor
    {
        const void* table;
        void* spare;
        char name[1];
    };

    Win32CrashHandler* Win32CrashHandler::s_current = nullptr;

    std::unique_ptr<CrashHandler> CrashHandler::install(const CrashReport& report, LogFile& log, const std::filesystem::path& reportFile, const std::filesystem::path& dumpFile)
    {
        auto handler = std::make_unique<Win32CrashHandler>(report, log, reportFile, dumpFile);

        if(!handler->start(reportFile))
            return nullptr;

        return handler;
    }

    Win32CrashHandler::Win32CrashHandler(const CrashReport& report, LogFile& log, const std::filesystem::path& reportFile, const std::filesystem::path& dumpFile)
        : m_report(report), m_log(log), m_dumpFile(dumpFile), m_executableDirectory(getExecutablePath().parent_path()),
          m_dumpName(core::toUtf8(dumpFile.filename())), m_reportName(core::toUtf8(reportFile.filename())),
          m_errorLine("[error] The program crashed. Report: " + core::toUtf8(reportFile) + "\n"),
          m_executableName(core::toUtf8(getExecutablePath().filename())), m_symbolName(core::toUtf8(getExecutablePath().stem()) + ".pdb")
    {

    }

    Win32CrashHandler::~Win32CrashHandler()
    {
        if(s_current == this)
        {
            SetUnhandledExceptionFilter(m_previousFilter);
            std::signal(SIGABRT, m_previousAbort);
            _set_abort_behavior(m_previousAbortBehavior, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
            _set_invalid_parameter_handler(m_previousBadArgument);
            _set_purecall_handler(m_previousPureCall);
            s_current = nullptr;
        }

        if(m_thread)
        {
            SetEvent(m_wake);
            WaitForSingleObject(m_thread, INFINITE);
            CloseHandle(m_thread);
        }

        if(m_wake)
            CloseHandle(m_wake);

        if(m_reportFile != INVALID_HANDLE_VALUE)
            CloseHandle(m_reportFile);
    }

    bool Win32CrashHandler::start(const std::filesystem::path& reportFile)
    {
        if(s_current)
            return false;

        m_reportFile = CreateFileW(reportFile.c_str(), GENERIC_WRITE | DELETE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

        if(m_reportFile == INVALID_HANDLE_VALUE)
        {
            VLX_ERROR("Failed to prepare the crash report, error {}", GetLastError());
            return false;
        }

        FILE_DISPOSITION_INFO disposition{TRUE};
        SetFileInformationByHandle(m_reportFile, FileDispositionInfo, &disposition, sizeof(disposition));

        m_wake = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        m_thread = m_wake ? CreateThread(nullptr, 0, &Win32CrashHandler::runThread, this, 0, &m_threadId) : nullptr;

        if(!m_thread)
        {
            VLX_ERROR("Failed to start the crash report thread, error {}", GetLastError());
            return false;
        }

        ULONG stackReserve = k_stackReserve;
        SetThreadStackGuarantee(&stackReserve);

        s_current = this;
        m_previousFilter = SetUnhandledExceptionFilter(&Win32CrashHandler::onFault);
        m_previousAbort = std::signal(SIGABRT, &Win32CrashHandler::onAbort);
        m_previousAbortBehavior = _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
        m_previousBadArgument = _set_invalid_parameter_handler(&Win32CrashHandler::onBadArgument);
        m_previousPureCall = _set_purecall_handler(&Win32CrashHandler::onPureCall);

        return true;
    }

    __declspec(noinline) void Win32CrashHandler::crash(std::string_view what)
    {
        CONTEXT context{};
        RtlCaptureContext(&context);
        stop(Cause::Reported, context, what);
    }

    LONG WINAPI Win32CrashHandler::onFault(EXCEPTION_POINTERS* pointers)
    {
        Request request;
        request.record = pointers->ExceptionRecord;
        request.context = pointers->ContextRecord;
        request.thrown = pointers->ExceptionRecord;
        request.thread = GetCurrentThreadId();
        request.exitCode = pointers->ExceptionRecord->ExceptionCode;

        s_current->handle(request);
    }

    __declspec(noinline) void __cdecl Win32CrashHandler::onAbort(int)
    {
        std::signal(SIGABRT, &Win32CrashHandler::onAbort);

        CONTEXT context{};
        RtlCaptureContext(&context);
        s_current->stop(Cause::Abort, context, {});
    }

    __declspec(noinline) void __cdecl Win32CrashHandler::onBadArgument(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, uintptr_t)
    {
        CONTEXT context{};
        RtlCaptureContext(&context);
        s_current->stop(Cause::BadArgument, context, {});
    }

    __declspec(noinline) void __cdecl Win32CrashHandler::onPureCall()
    {
        CONTEXT context{};
        RtlCaptureContext(&context);
        s_current->stop(Cause::PureCall, context, {});
    }

    DWORD WINAPI Win32CrashHandler::runThread(void* handler)
    {
        static_cast<Win32CrashHandler*>(handler)->run();
        return 0;
    }

    void Win32CrashHandler::end(UINT exitCode)
    {
        TerminateProcess(GetCurrentProcess(), exitCode);

        while(true)
            Sleep(INFINITE);
    }

    void Win32CrashHandler::stop(Cause cause, CONTEXT& context, std::string_view what)
    {
        if(IsDebuggerPresent())
            __debugbreak();

        EXCEPTION_RECORD record{};
        record.ExceptionCode = STATUS_FATAL_APP_EXIT;
        record.ExceptionFlags = EXCEPTION_NONCONTINUABLE;
        record.ExceptionAddress = reinterpret_cast<void*>(context.Rip);

        Request request;
        request.cause = cause;
        request.record = &record;
        request.context = &context;
        request.thrown = static_cast<const EXCEPTION_RECORD*>(*__current_exception());
        request.what = what;
        request.thread = GetCurrentThreadId();

        handle(request);
    }

    void Win32CrashHandler::handle(const Request& request)
    {
        if(request.thread == m_threadId)
            end(request.exitCode);

        const Request* expected = nullptr;

        if(m_request.compare_exchange_strong(expected, &request))
        {
            SetEvent(m_wake);
            WaitForSingleObject(m_thread, k_maxWait);
            end(request.exitCode);
        }

        while(true)
            Sleep(INFINITE);
    }

    void Win32CrashHandler::run()
    {
        WaitForSingleObject(m_wake, INFINITE);

        const Request* const request = m_request;

        if(!request)
            return;

        m_crash.time = std::chrono::system_clock::now();
        m_crash.thread = request->thread;
        m_crash.note.set("The program was too broken to read the names of the functions.");

        readFrames(*request);
        describe(*request);
        writeReport();
        announce();

        writeDump(*request);
        readNames();
        writeReport();

        end(request->exitCode);
    }

    void Win32CrashHandler::describe(const Request& request)
    {
        std::array<char, 640> storage;
        TextBuffer what(storage);

        switch(request.cause)
        {
            case Cause::Fault:
                if(request.record->ExceptionCode != k_cppException || !describeException(*request.record, what))
                    describeFault(*request.record, what);
                break;

            case Cause::Abort:
                break;

            case Cause::BadArgument:
                what.append("A C++ runtime function was called with a wrong argument.");
                break;

            case Cause::PureCall:
                what.append("A virtual function without a body was called, most likely on an object that is being created or destroyed.");
                break;

            case Cause::Reported:
                what.append(request.what);
                break;
        }

        if(!what.getText().empty())
            m_crash.what.set(what.getText());
        else if(m_crash.what.isEmpty())
            m_crash.what.set("The program stopped itself (abort).");
    }

    void Win32CrashHandler::readFrames(const Request& request)
    {
        std::array<uint64_t, k_maxAddresses> addresses;
        size_t count = walkStack(*request.context, addresses.data(), addresses.size());

        const bool isThrown = request.cause == Cause::Fault && request.record->ExceptionCode == k_cppException;
        const size_t ownFrames = request.cause == Cause::Fault ? 0 : request.cause == Cause::Reported ? 2 : 1;
        const uint64_t terminate = reinterpret_cast<uint64_t>(&::terminate);

        size_t first = std::min(ownFrames, count);

        if(isThrown || (request.cause != Cause::Fault && request.cause != Cause::Reported))
        {
            bool isTerminate = false;

            for(; first < count && isRuntime(addresses[first]); ++first)
                isTerminate = isTerminate || isInFunction(addresses[first], terminate);

            if(isTerminate)
            {
                std::array<char, 640> storage;
                TextBuffer what(storage);

                if(!request.thrown || !describeException(*request.thrown, what))
                    what.append("The program stopped itself (std::terminate).");

                m_crash.what.set(what.getText());
            }
        }

        if(first == count)
            first = 0;

        while(count > first + 1 && isRuntime(addresses[count - 1]))
            --count;

        m_startsAtFault = first == 0 && request.cause == Cause::Fault;
        m_addressCount = std::min(count - first, m_addresses.size());
        std::copy_n(addresses.begin() + static_cast<std::ptrdiff_t>(first), m_addressCount, m_addresses.begin());

        for(size_t i = 0; i < m_addressCount; ++i)
        {
            CrashFrame& frame = m_crash.frames[i];
            frame.address = m_addresses[i];
            frame.module.set(findModule(m_addresses[i], frame.moduleOffset));
        }

        m_crash.frameCount = m_addressCount;
    }

    void Win32CrashHandler::findSymbolDirectories()
    {
        m_symbolDirectoriesSize = 0;
        addSymbolDirectory(m_executableDirectory.native());

        for(size_t i = 0; i < m_addressCount; ++i)
        {
            void* image{nullptr};

            if(!RtlPcToFileHeader(reinterpret_cast<void*>(m_addresses[i]), &image))
                continue;

            std::array<wchar_t, 1024> storage;
            const DWORD size = GetModuleFileNameW(static_cast<HMODULE>(image), storage.data(), static_cast<DWORD>(storage.size()));
            const std::wstring_view file(storage.data(), size);

            addSymbolDirectory(file.substr(0, file.find_last_of(L'\\')));
        }
    }

    void Win32CrashHandler::addSymbolDirectory(std::wstring_view directory)
    {
        const size_t start = m_symbolDirectoriesSize;
        const size_t end = start + directory.size() + 1;

        if(directory.empty() || end >= m_symbolDirectories.size())
            return;

        std::copy(directory.begin(), directory.end(), m_symbolDirectories.begin() + start);
        m_symbolDirectories[end - 1] = L';';

        const std::wstring_view all(m_symbolDirectories.data(), end);

        if(all.find(all.substr(start)) == start)
            m_symbolDirectoriesSize = end;

        m_symbolDirectories[m_symbolDirectoriesSize] = L'\0';
    }

    void Win32CrashHandler::readNames()
    {
        const HANDLE process = GetCurrentProcess();

        findSymbolDirectories();
        SymSetOptions(SYMOPT_UNDNAME | SYMOPT_LOAD_LINES | SYMOPT_DEFERRED_LOADS | SYMOPT_FAIL_CRITICAL_ERRORS | SYMOPT_NO_PROMPTS | SYMOPT_DISABLE_SYMSRV_AUTODETECT);

        if(!SymInitializeW(process, m_symbolDirectories.data(), TRUE))
        {
            SymSetSearchPathW(process, m_symbolDirectories.data());
            SymRefreshModuleList(process);
        }

        m_crash.frameCount = 0;

        for(size_t i = 0; i < m_addressCount; ++i)
        {
            const bool isReturnAddress = i > 0 || !m_startsAtFault;
            const uint64_t address = m_addresses[i] - (isReturnAddress && m_addresses[i] > 0 ? 1 : 0);

            const DWORD inlineCount = SymAddrIncludeInlineTrace(process, address);
            DWORD inlineContext{0};
            DWORD frameIndex{0};

            if(inlineCount > 0 && SymQueryInlineTrace(process, address, INLINE_FRAME_CONTEXT_INIT, address, address, &inlineContext, &frameIndex))
            {
                for(DWORD inlined = 0; inlined < inlineCount; ++inlined)
                    addNamedFrame(address, inlineContext + inlined);

                addNamedFrame(address, inlineContext + inlineCount);
            }
            else
                addNamedFrame(address, INLINE_FRAME_CONTEXT_IGNORE);

            if(m_crash.frameCount > 0 && m_crash.frames[m_crash.frameCount - 1].function.get() == "main")
                break;
        }

        if(hasSymbols(reinterpret_cast<uint64_t>(m_executable)))
        {
            m_crash.note.set({});
            return;
        }

        std::array<char, 160> storage;
        TextBuffer note(storage);
        note.append("The names are missing, because ").append(m_symbolName).append(" of this build is not beside the program.");
        m_crash.note.set(note.getText());
    }

    void Win32CrashHandler::addNamedFrame(uint64_t address, DWORD inlineContext)
    {
        if(m_crash.frameCount == Crash::k_maxFrames)
            return;

        const HANDLE process = GetCurrentProcess();

        CrashFrame& frame = m_crash.frames[m_crash.frameCount++];
        frame.address = address;
        frame.module.set(findModule(address, frame.moduleOffset));
        frame.function.set({});
        frame.file.set({});

        auto* const symbol = reinterpret_cast<SYMBOL_INFOW*>(m_symbolStorage.data());
        *symbol = {};
        symbol->SizeOfStruct = sizeof(SYMBOL_INFOW);
        symbol->MaxNameLen = k_maxSymbolName;

        DWORD64 symbolOffset{0};

        if(!SymFromInlineContextW(process, address, inlineContext, &symbolOffset, symbol) || !hasSymbols(address))
            return;

        setWide(frame.function, symbol->Name);

        IMAGEHLP_LINEW64 line{};
        line.SizeOfStruct = sizeof(line);
        DWORD lineOffset{0};

        if(SymGetLineFromInlineContextW(process, address, inlineContext, 0, &lineOffset, &line))
        {
            setWide(frame.file, line.FileName);
            frame.line = line.LineNumber;
        }
    }

    void Win32CrashHandler::writeReport()
    {
        m_text.clear();
        m_report.write(m_crash, m_text);

        FILE_DISPOSITION_INFO disposition{FALSE};
        SetFileInformationByHandle(m_reportFile, FileDispositionInfo, &disposition, sizeof(disposition));

        const std::string_view text = m_text.getText();
        DWORD written{0};

        SetFilePointerEx(m_reportFile, {}, nullptr, FILE_BEGIN);
        WriteFile(m_reportFile, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
        SetEndOfFile(m_reportFile);
    }

    void Win32CrashHandler::announce()
    {
        m_text.clear();
        m_report.appendMessageStart(m_text, m_crash.time, core::LogLevel::Error);
        m_text.append("The program crashed, see ").append(m_reportName).append("\n");
        m_log.append(m_text.getText());

        DWORD written{0};
        WriteFile(GetStdHandle(STD_ERROR_HANDLE), m_errorLine.data(), static_cast<DWORD>(m_errorLine.size()), &written, nullptr);
    }

    void Win32CrashHandler::writeDump(const Request& request)
    {
        const HANDLE file = CreateFileW(m_dumpFile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

        if(file == INVALID_HANDLE_VALUE)
            return;

        EXCEPTION_POINTERS pointers{request.record, request.context};
        MINIDUMP_EXCEPTION_INFORMATION exception{request.thread, &pointers, FALSE};

        const auto type = static_cast<MINIDUMP_TYPE>(MiniDumpNormal | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules | MiniDumpWithIndirectlyReferencedMemory);
        const bool isWritten = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, type, &exception, nullptr, nullptr);

        CloseHandle(file);

        if(isWritten)
            m_crash.dumpFile.set(m_dumpName);
        else
            DeleteFileW(m_dumpFile.c_str());
    }

    size_t Win32CrashHandler::walkStack(CONTEXT context, uint64_t* addresses, size_t capacity)
    {
        size_t count = 0;

        __try
        {
            while(count < capacity)
            {
                addresses[count++] = context.Rip;

                DWORD64 image{0};
                RUNTIME_FUNCTION* const function = RtlLookupFunctionEntry(context.Rip, &image, nullptr);

                if(function)
                {
                    void* handlerData{nullptr};
                    DWORD64 establisher{0};
                    RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, context.Rip, function, &context, &handlerData, &establisher, nullptr);
                }
                else
                {
                    context.Rip = *reinterpret_cast<const DWORD64*>(context.Rsp);
                    context.Rsp += sizeof(DWORD64);
                }

                if(context.Rip == 0)
                    break;
            }
        }
        __except(EXCEPTION_EXECUTE_HANDLER)
        {

        }

        return count;
    }

    void Win32CrashHandler::describeFault(const EXCEPTION_RECORD& record, TextBuffer& out)
    {
        switch(record.ExceptionCode)
        {
            case EXCEPTION_ACCESS_VIOLATION:
            {
                constexpr ULONG_PTR k_write = 1;
                constexpr ULONG_PTR k_execute = 8;

                const uint64_t address = record.ExceptionInformation[1];
                const ULONG_PTR access = record.ExceptionInformation[0];

                out.append(address < k_nullRange ? "A null pointer was used: the program " : "The program ");
                out.append(access == k_write ? "wrote to" : access == k_execute ? "tried to run code at" : "read from");
                out.append(" address ").appendHex(address);
                out.append(address < k_nullRange ? "." : ", which it must not use.");
                return;
            }

            case EXCEPTION_STACK_OVERFLOW:
                out.append("The stack is full, most likely because a function calls itself without an end.");
                return;

            case EXCEPTION_INT_DIVIDE_BY_ZERO:
                out.append("A whole number was divided by zero.");
                return;

            case EXCEPTION_ILLEGAL_INSTRUCTION:
                out.append("The processor was told to run something that is no valid code.");
                return;

            case EXCEPTION_IN_PAGE_ERROR:
                out.append("A part of the program or of a file could not be read from the disk.");
                return;

            default:
                out.append("Windows stopped the program with error ").appendHex(record.ExceptionCode).append(".");
        }
    }

    bool Win32CrashHandler::describeException(const EXCEPTION_RECORD& record, TextBuffer& out)
    {
        if(record.ExceptionCode != k_cppException || record.NumberParameters < 4 || !record.ExceptionInformation[2])
            return false;

        out.append("Nobody caught an exception");

        __try
        {
            const auto* const object = reinterpret_cast<const std::byte*>(record.ExceptionInformation[1]);
            const auto* const info = reinterpret_cast<const ThrowInfo*>(record.ExceptionInformation[2]);
            const auto* const image = reinterpret_cast<const std::byte*>(record.ExceptionInformation[3]);
            const auto* const types = reinterpret_cast<const CatchableTypes*>(image + info->catchableTypes);

            for(int32_t i = 0; i < types->count; ++i)
            {
                const auto* const type = reinterpret_cast<const CatchableType*>(image + types->types[i]);
                const std::string_view name = reinterpret_cast<const TypeDescriptor*>(image + type->type)->name;

                if(i == 0)
                {
                    out.append(": ");
                    appendTypeName(name, out);
                }

                if(name == ".?AVexception@std@@" && type->virtualBase < 0)
                    out.append(", \"").append(reinterpret_cast<const std::exception*>(object + type->objectOffset)->what()).append("\"");
            }
        }
        __except(EXCEPTION_EXECUTE_HANDLER)
        {

        }

        out.append(".");
        return true;
    }

    void Win32CrashHandler::appendTypeName(std::string_view name, TextBuffer& out)
    {
        constexpr size_t k_prefixSize = 4;
        constexpr std::string_view k_end = "@@";

        const bool isClass = name.starts_with(".?AV") || name.starts_with(".?AU");

        if(!isClass || !name.ends_with(k_end) || name.find_first_of("?$", k_prefixSize) != std::string_view::npos)
        {
            out.append(name);
            return;
        }

        name = name.substr(k_prefixSize, name.size() - k_prefixSize - k_end.size());

        while(true)
        {
            const size_t split = name.rfind('@');

            if(split == std::string_view::npos)
            {
                out.append(name);
                return;
            }

            out.append(name.substr(split + 1)).append("::");
            name = name.substr(0, split);
        }
    }

    const char* Win32CrashHandler::readModuleName(const std::byte* image)
    {
        __try
        {
            const auto* const dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
            const auto* const header = reinterpret_cast<const IMAGE_NT_HEADERS*>(image + dos->e_lfanew);
            const IMAGE_DATA_DIRECTORY& directory = header->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];

            if(directory.VirtualAddress == 0)
                return "";

            const auto* const exports = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(image + directory.VirtualAddress);
            return reinterpret_cast<const char*>(image + exports->Name);
        }
        __except(EXCEPTION_EXECUTE_HANDLER)
        {
            return "";
        }
    }

    bool Win32CrashHandler::isInFunction(uint64_t address, uint64_t function)
    {
        DWORD64 image{0};
        const RUNTIME_FUNCTION* const entry = RtlLookupFunctionEntry(address, &image, nullptr);

        return entry && image + entry->BeginAddress == function;
    }

    std::string_view Win32CrashHandler::findModule(uint64_t address, uint64_t& offset) const
    {
        void* image{nullptr};
        RtlPcToFileHeader(reinterpret_cast<void*>(address), &image);

        if(!image)
            return {};

        offset = address - reinterpret_cast<uint64_t>(image);

        if(image == m_executable)
            return m_executableName;

        const std::string_view name = readModuleName(static_cast<const std::byte*>(image));
        return name.empty() ? "unknown module" : name;
    }

    bool Win32CrashHandler::isRuntime(uint64_t address) const
    {
        constexpr std::array<std::string_view, 6> k_runtime{"ntdll", "kernel32", "kernelbase", "ucrtbase", "vcruntime140", "msvcp140"};

        uint64_t offset{0};
        const std::string_view name = findModule(address, offset);

        return std::any_of(k_runtime.begin(), k_runtime.end(), [name](std::string_view module) { return matchPath(name, 0, module) > 0; });
    }

    bool Win32CrashHandler::hasSymbols(uint64_t address) const
    {
        IMAGEHLP_MODULEW64 module{};
        module.SizeOfStruct = sizeof(module);

        return SymGetModuleInfoW64(GetCurrentProcess(), address, &module) && module.SymType == SymPdb;
    }
} //namespace vlx::platform

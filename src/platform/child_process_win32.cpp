#include "vellumix/platform/child_process.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <array>
#include <cstddef>
#include <string_view>
#include <utility>

namespace vlx::platform
{
    namespace
    {
        class Handle
        {
        public:
            Handle() = default;

            explicit Handle(HANDLE handle) : m_handle(handle != INVALID_HANDLE_VALUE ? handle : nullptr)
            {

            }

            Handle(Handle&& other) noexcept : m_handle(std::exchange(other.m_handle, nullptr))
            {

            }

            Handle& operator=(Handle&& other) noexcept
            {
                std::swap(m_handle, other.m_handle);
                return *this;
            }

            ~Handle()
            {
                if(m_handle)
                    CloseHandle(m_handle);
            }

            HANDLE get() const
            {
                return m_handle;
            }

            explicit operator bool() const
            {
                return m_handle != nullptr;
            }

        private:
            HANDLE m_handle{nullptr};
        };

        class InheritedHandles
        {
        public:
            explicit InheritedHandles(std::array<HANDLE, 2> handles) : m_handles(handles)
            {
                SIZE_T size = 0;
                InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
                m_storage.resize(size);

                if(!InitializeProcThreadAttributeList(get(), 1, 0, &size))
                    return;

                m_initialized = true;
                m_valid = UpdateProcThreadAttribute(get(), 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, m_handles.data(), sizeof(m_handles), nullptr, nullptr);
            }

            ~InheritedHandles()
            {
                if(m_initialized)
                    DeleteProcThreadAttributeList(get());
            }

            InheritedHandles(const InheritedHandles&) = delete;
            InheritedHandles& operator=(const InheritedHandles&) = delete;

            LPPROC_THREAD_ATTRIBUTE_LIST get()
            {
                return reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(m_storage.data());
            }

            bool isValid() const
            {
                return m_valid;
            }

        private:
            std::array<HANDLE, 2> m_handles;
            std::vector<std::byte> m_storage;
            bool m_initialized{false};
            bool m_valid{false};
        };

        std::wstring quote(std::wstring_view argument)
        {
            std::wstring result = L"\"";
            size_t backslashes = 0;

            for(const wchar_t character : argument)
            {
                if(character == L'\\')
                {
                    ++backslashes;
                    continue;
                }

                result.append(character == L'"' ? backslashes * 2 + 1 : backslashes, L'\\');
                result += character;
                backslashes = 0;
            }

            result.append(backslashes * 2, L'\\');
            result += L'"';
            return result;
        }

        std::wstring makeCommandLine(const ChildProcessDesc& desc)
        {
            std::wstring result = quote(desc.executable.native());

            for(const std::string& argument : desc.arguments)
            {
                result += L' ';
                result += quote(core::fromUtf8(argument).native());
            }

            return result;
        }

        BOOL CALLBACK closeWindow(HWND window, LPARAM parameter)
        {
            DWORD processId = 0;
            GetWindowThreadProcessId(window, &processId);

            const bool hasTitleBar = (GetWindowLongW(window, GWL_STYLE) & WS_CAPTION) == WS_CAPTION;

            if(processId == static_cast<DWORD>(parameter) && hasTitleBar)
                PostMessageW(window, WM_CLOSE, 0, 0);

            return TRUE;
        }
    } //namespace

    struct ChildProcess::Impl
    {
        bool endWithParent();

        Handle process;
        Handle job;
        DWORD id{0};
    };

    bool ChildProcess::Impl::endWithParent()
    {
        job = Handle(CreateJobObjectW(nullptr, nullptr));

        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;

        return job && SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits)) && AssignProcessToJobObject(job.get(), process.get());
    }

    std::unique_ptr<ChildProcess> ChildProcess::start(const ChildProcessDesc& desc)
    {
        SECURITY_ATTRIBUTES inheritable{};
        inheritable.nLength = sizeof(inheritable);
        inheritable.bInheritHandle = TRUE;

        const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
        const Handle input(CreateFileW(L"NUL", GENERIC_READ, share, &inheritable, OPEN_EXISTING, 0, nullptr));
        const Handle log(CreateFileW(desc.logFile.empty() ? L"NUL" : desc.logFile.c_str(), GENERIC_WRITE, share, &inheritable, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));

        if(!input || !log)
        {
            VLX_ERROR("Failed to open {}, error {}", core::toUtf8(desc.logFile), GetLastError());
            return nullptr;
        }

        InheritedHandles inherited({input.get(), log.get()});

        if(!inherited.isValid())
        {
            VLX_ERROR("Failed to prepare handles for a child process, error {}", GetLastError());
            return nullptr;
        }

        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput = input.get();
        startup.StartupInfo.hStdOutput = log.get();
        startup.StartupInfo.hStdError = log.get();
        startup.lpAttributeList = inherited.get();

        std::wstring commandLine = makeCommandLine(desc);
        PROCESS_INFORMATION information{};

        if(!CreateProcessW(desc.executable.c_str(), commandLine.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, desc.workingDirectory.c_str(), &startup.StartupInfo, &information))
        {
            VLX_ERROR("Failed to start {}, error {}", core::toUtf8(desc.executable), GetLastError());
            return nullptr;
        }

        CloseHandle(information.hThread);

        auto impl = std::make_unique<Impl>();
        impl->process = Handle(information.hProcess);
        impl->id = information.dwProcessId;

        if(desc.endWithParent && !impl->endWithParent())
            VLX_WARN("{} can outlive this process, error {}", desc.executable.string(), GetLastError());

        return std::unique_ptr<ChildProcess>(new ChildProcess(std::move(impl)));
    }

    ChildProcess::ChildProcess(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }

    ChildProcess::~ChildProcess() = default;

    bool ChildProcess::isRunning() const
    {
        return WaitForSingleObject(m_impl->process.get(), 0) == WAIT_TIMEOUT;
    }

    int ChildProcess::getExitCode() const
    {
        DWORD code = 0;
        GetExitCodeProcess(m_impl->process.get(), &code);
        return static_cast<int>(code);
    }

    uint32_t ChildProcess::getId() const
    {
        return m_impl->id;
    }

    void ChildProcess::requestClose()
    {
        EnumWindows(closeWindow, static_cast<LPARAM>(m_impl->id));
    }

    void ChildProcess::terminate()
    {
        TerminateProcess(m_impl->process.get(), 1);
    }
} //namespace vlx::platform

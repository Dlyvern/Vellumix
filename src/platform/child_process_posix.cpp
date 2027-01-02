#include "vellumix/platform/child_process.hpp"

#include "vellumix/core/log.hpp"

#include <cerrno>
#include <csignal>
#include <cstring>
#include <utility>

#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef __linux__
#include <sys/prctl.h>
#endif

namespace vlx::platform
{
    struct ChildProcess::Impl
    {
        void update();

        pid_t id{-1};
        bool running{true};
        int exitCode{0};
    };

    void ChildProcess::Impl::update()
    {
        int status = 0;

        if(!running || waitpid(id, &status, WNOHANG) != id)
            return;

        running = false;
        exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    }

    std::unique_ptr<ChildProcess> ChildProcess::start(const ChildProcessDesc& desc)
    {
        std::string executable = desc.executable.string();
        std::vector<std::string> arguments = desc.arguments;
        std::vector<char*> argv{executable.data()};

        for(std::string& argument : arguments)
            argv.push_back(argument.data());

        argv.push_back(nullptr);

        const int input = open("/dev/null", O_RDONLY | O_CLOEXEC);
        const int log = open(desc.logFile.empty() ? "/dev/null" : desc.logFile.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
        const pid_t id = input >= 0 && log >= 0 ? fork() : -1;

        if(id == 0)
        {
            setsid();

#ifdef __linux__
            if(desc.endWithParent)
                prctl(PR_SET_PDEATHSIG, SIGTERM);
#endif

            if(chdir(desc.workingDirectory.c_str()) == 0 && dup2(input, STDIN_FILENO) >= 0 && dup2(log, STDOUT_FILENO) >= 0 && dup2(log, STDERR_FILENO) >= 0)
                execv(executable.c_str(), argv.data());

            _exit(127);
        }

        const int error = errno;

        if(input >= 0)
            close(input);

        if(log >= 0)
            close(log);

        if(id < 0)
        {
            VLX_ERROR("Failed to start {}: {}", executable, std::strerror(error));
            return nullptr;
        }

        auto impl = std::make_unique<Impl>();
        impl->id = id;

        return std::unique_ptr<ChildProcess>(new ChildProcess(std::move(impl)));
    }

    ChildProcess::ChildProcess(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }

    ChildProcess::~ChildProcess() = default;

    bool ChildProcess::isRunning() const
    {
        m_impl->update();
        return m_impl->running;
    }

    int ChildProcess::getExitCode() const
    {
        m_impl->update();
        return m_impl->exitCode;
    }

    uint32_t ChildProcess::getId() const
    {
        return static_cast<uint32_t>(m_impl->id);
    }

    void ChildProcess::requestClose()
    {
        if(isRunning())
            kill(m_impl->id, SIGTERM);
    }

    void ChildProcess::terminate()
    {
        if(isRunning())
            kill(m_impl->id, SIGKILL);
    }
} //namespace vlx::platform

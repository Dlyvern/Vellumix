#ifndef VLX_PLATFORM_CHILD_PROCESS_HPP
#define VLX_PLATFORM_CHILD_PROCESS_HPP

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace vlx::platform
{
    struct ChildProcessDesc
    {
        std::filesystem::path executable;
        std::vector<std::string> arguments;
        std::filesystem::path workingDirectory;
        std::filesystem::path logFile;
        bool endWithParent{false};
    };

    class ChildProcess
    {
    public:
        static std::unique_ptr<ChildProcess> start(const ChildProcessDesc& desc);
        ~ChildProcess();
        ChildProcess(const ChildProcess&) = delete;
        ChildProcess& operator=(const ChildProcess&) = delete;

        bool isRunning() const;
        int getExitCode() const;
        uint32_t getId() const;

        void requestClose();
        void terminate();

    private:
        struct Impl;
        explicit ChildProcess(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };
} //namespace vlx::platform

#endif //VLX_PLATFORM_CHILD_PROCESS_HPP

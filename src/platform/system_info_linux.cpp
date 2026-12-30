#include "system_info.hpp"

#include "vellumix/platform/process.hpp"

#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdlib>
#include <ctime>
#include <fstream>
#include <string_view>
#include <system_error>

namespace vlx::platform
{
    namespace
    {
        std::string readValue(const char* file, std::string_view key, char separator)
        {
            std::ifstream stream(file);
            std::string line;

            while(std::getline(stream, line))
            {
                const size_t split = line.find(separator);

                if(!line.starts_with(key) || split == std::string::npos)
                    continue;

                std::string value = line.substr(split + 1);

                while(!value.empty() && (value.front() == ' ' || value.front() == '"'))
                    value.erase(0, 1);

                while(!value.empty() && (value.back() == ' ' || value.back() == '"'))
                    value.pop_back();

                return value;
            }

            return {};
        }
    } //namespace

    std::string getSystemName()
    {
        const std::string name = readValue("/etc/os-release", "PRETTY_NAME", '=');
        return name.empty() ? "Linux" : name;
    }

    std::string getProcessorName()
    {
        return readValue("/proc/cpuinfo", "model name", ':');
    }

    uint64_t getSystemMemory()
    {
        return static_cast<uint64_t>(sysconf(_SC_PHYS_PAGES)) * static_cast<uint64_t>(sysconf(_SC_PAGESIZE));
    }

    std::filesystem::path getHomeDirectory()
    {
        const char* const home = std::getenv("HOME");
        return home ? home : "";
    }

    std::filesystem::path getExecutablePath()
    {
        std::error_code error;
        return std::filesystem::read_symlink("/proc/self/exe", error);
    }

    std::chrono::system_clock::time_point getBuildTime()
    {
        struct stat status{};

        if(stat("/proc/self/exe", &status) != 0)
            return {};

        return std::chrono::system_clock::from_time_t(status.st_mtime);
    }

    uint32_t getProcessId()
    {
        return static_cast<uint32_t>(getpid());
    }

    uint64_t getThreadId()
    {
        return static_cast<uint64_t>(syscall(SYS_gettid));
    }

    std::chrono::seconds getUtcOffset()
    {
        const std::time_t now = std::time(nullptr);
        std::tm local{};
        localtime_r(&now, &local);

        return std::chrono::seconds(local.tm_gmtoff);
    }
} //namespace vlx::platform

#ifndef VLX_PLATFORM_SYSTEM_INFO_HPP
#define VLX_PLATFORM_SYSTEM_INFO_HPP

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>

namespace vlx::platform
{
    std::string getSystemName();
    std::string getProcessorName();
    uint64_t getSystemMemory();

    std::filesystem::path getHomeDirectory();
    std::filesystem::path getExecutablePath();
    std::chrono::system_clock::time_point getBuildTime();

    uint32_t getProcessId();
    uint64_t getThreadId();
    std::chrono::seconds getUtcOffset();
} //namespace vlx::platform

#endif //VLX_PLATFORM_SYSTEM_INFO_HPP

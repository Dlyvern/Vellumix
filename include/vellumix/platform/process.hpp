#ifndef VLX_PLATFORM_PROCESS_HPP
#define VLX_PLATFORM_PROCESS_HPP

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace vlx::platform
{
    struct ProcessMemory
    {
        uint64_t workingSet{0};
        uint64_t privateBytes{0};
    };

    ProcessMemory getProcessMemory();

    std::filesystem::path getExecutablePath();
    std::filesystem::path getExecutableDirectory();

    std::vector<std::string> getArguments(int argc, char** argv);

} //namespace vlx::platform

#endif //VLX_PLATFORM_PROCESS_HPP

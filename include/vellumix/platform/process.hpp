#ifndef VLX_PLATFORM_PROCESS_HPP
#define VLX_PLATFORM_PROCESS_HPP

#include <cstdint>

namespace vlx::platform
{
    struct ProcessMemory
    {
        uint64_t workingSet{0};
        uint64_t privateBytes{0};
    };

    ProcessMemory getProcessMemory();

} //namespace vlx::platform

#endif //VLX_PLATFORM_PROCESS_HPP

#include "vellumix/platform/process.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <psapi.h>

namespace vlx::platform
{
    ProcessMemory getProcessMemory()
    {
        PROCESS_MEMORY_COUNTERS_EX counters{};
        counters.cb = sizeof(counters);

        if(!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters)))
            return {};

        ProcessMemory memory;
        memory.workingSet = counters.WorkingSetSize;
        memory.privateBytes = counters.PrivateUsage;

        return memory;
    }

} //namespace vlx::platform

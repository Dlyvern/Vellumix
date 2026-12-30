#include "vellumix/platform/process.hpp"

#include "vellumix/core/path.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <psapi.h>
#include <shellapi.h>

#include <memory>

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

    std::vector<std::string> getArguments(int, char**)
    {
        int count = 0;
        const std::unique_ptr<wchar_t*[], decltype(&LocalFree)> commandLine(CommandLineToArgvW(GetCommandLineW(), &count), &LocalFree);
        std::vector<std::string> arguments;

        for(int i = 1; i < count; ++i)
            arguments.push_back(core::toUtf8(commandLine[i]));

        return arguments;
    }
} //namespace vlx::platform

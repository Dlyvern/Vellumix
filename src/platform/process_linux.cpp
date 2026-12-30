#include "vellumix/platform/process.hpp"

#include <fstream>
#include <string>

namespace vlx::platform
{
    ProcessMemory getProcessMemory()
    {
        std::ifstream status("/proc/self/status");

        ProcessMemory memory;
        std::string key;

        while(status >> key)
        {
            uint64_t kilobytes{0};

            if(key == "VmRSS:" && status >> kilobytes)
                memory.workingSet = kilobytes * 1024;
            else if(key == "RssAnon:" && status >> kilobytes)
                memory.privateBytes = kilobytes * 1024;

            status.ignore(256, '\n');
        }

        return memory;
    }

    std::vector<std::string> getArguments(int argc, char** argv)
    {
        return std::vector<std::string>(argv + 1, argv + argc);
    }
} //namespace vlx::platform

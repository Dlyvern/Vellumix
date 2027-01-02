#include "vellumix/platform/build_tools.hpp"

#include <cstdlib>
#include <sstream>
#include <string>

#include <unistd.h>

namespace vlx::platform
{
    static std::filesystem::path findInPath(const char* program)
    {
        const char* const variable = std::getenv("PATH");
        std::istringstream folders(variable ? variable : "");
        std::string folder;

        while(std::getline(folders, folder, ':'))
        {
            const std::filesystem::path file = std::filesystem::path(folder) / program;

            if(!folder.empty() && access(file.c_str(), X_OK) == 0)
                return file;
        }

        return {};
    }

    std::filesystem::path findCMake()
    {
        return findInPath("cmake");
    }

    std::filesystem::path findVsCode()
    {
        return findInPath("code");
    }
} //namespace vlx::platform

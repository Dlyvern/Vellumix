#include "vellumix/platform/user_directory.hpp"

#include "vellumix/core/log.hpp"

#include <cstdlib>

namespace vlx::platform
{
    std::filesystem::path getUserConfigDirectory()
    {
        if(const char* config = std::getenv("XDG_CONFIG_HOME"); config && std::filesystem::path(config).is_absolute())
            return config;

        if(const char* home = std::getenv("HOME"); home && *home)
            return std::filesystem::path(home) / ".config";

        VLX_ERROR("Failed to find the user config directory, HOME is not set");
        return {};
    }
} //namespace vlx::platform

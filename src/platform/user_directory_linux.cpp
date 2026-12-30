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

    std::filesystem::path getUserLogDirectory()
    {
        if(const char* state = std::getenv("XDG_STATE_HOME"); state && std::filesystem::path(state).is_absolute())
            return state;

        if(const char* home = std::getenv("HOME"); home && *home)
            return std::filesystem::path(home) / ".local" / "state";

        VLX_ERROR("Failed to find the user log directory, HOME is not set");
        return {};
    }

    std::filesystem::path getUserCacheDirectory()
    {
        if(const char* cache = std::getenv("XDG_CACHE_HOME"); cache && std::filesystem::path(cache).is_absolute())
            return cache;

        if(const char* home = std::getenv("HOME"); home && *home)
            return std::filesystem::path(home) / ".cache";

        VLX_ERROR("Failed to find the user cache directory, HOME is not set");
        return {};
    }
} //namespace vlx::platform

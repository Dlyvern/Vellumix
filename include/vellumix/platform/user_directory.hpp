#ifndef VLX_PLATFORM_USER_DIRECTORY_HPP
#define VLX_PLATFORM_USER_DIRECTORY_HPP

#include <filesystem>

namespace vlx::platform
{
    std::filesystem::path getUserConfigDirectory();
    std::filesystem::path getUserLogDirectory();
} //namespace vlx::platform

#endif //VLX_PLATFORM_USER_DIRECTORY_HPP

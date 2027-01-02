#ifndef VLX_PLATFORM_BUILD_TOOLS_HPP
#define VLX_PLATFORM_BUILD_TOOLS_HPP

#include <filesystem>

namespace vlx::platform
{
    std::filesystem::path findCMake();
    std::filesystem::path findVsCode();
} //namespace vlx::platform

#endif //VLX_PLATFORM_BUILD_TOOLS_HPP

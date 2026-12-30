#ifndef VLX_PLATFORM_OPEN_SOURCE_FILE_HPP
#define VLX_PLATFORM_OPEN_SOURCE_FILE_HPP

#include <filesystem>

namespace vlx::platform
{
    bool openSourceFile(const std::filesystem::path& file);
} //namespace vlx::platform

#endif //VLX_PLATFORM_OPEN_SOURCE_FILE_HPP

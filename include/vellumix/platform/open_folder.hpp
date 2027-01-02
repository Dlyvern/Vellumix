#ifndef VLX_PLATFORM_OPEN_FOLDER_HPP
#define VLX_PLATFORM_OPEN_FOLDER_HPP

#include <filesystem>

namespace vlx::platform
{
    bool openFolder(const std::filesystem::path& folder);
    bool showInFolder(const std::filesystem::path& file);
} //namespace vlx::platform

#endif //VLX_PLATFORM_OPEN_FOLDER_HPP

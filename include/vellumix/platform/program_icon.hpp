#ifndef VLX_PLATFORM_PROGRAM_ICON_HPP
#define VLX_PLATFORM_PROGRAM_ICON_HPP

#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace vlx::platform
{
    struct IconPicture
    {
        uint32_t side{0};
        std::vector<uint8_t> pixels;
    };

    bool setProgramIcon(const std::filesystem::path& program, std::span<const IconPicture> pictures);
} //namespace vlx::platform

#endif //VLX_PLATFORM_PROGRAM_ICON_HPP

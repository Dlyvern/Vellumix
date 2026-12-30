#ifndef VLX_EDITOR_GAME_ICON_HPP
#define VLX_EDITOR_GAME_ICON_HPP

#include "vellumix/platform/program_icon.hpp"

#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace vlx::editor
{
    struct GameIcon
    {
        static constexpr uint32_t k_largestSide = 256;

        uint32_t sourceWidth{0};
        uint32_t sourceHeight{0};
        std::vector<platform::IconPicture> pictures;

        static GameIcon load(const std::filesystem::path& file);
        static platform::IconPicture makePicture(std::span<const uint8_t> pixels, uint32_t width, uint32_t height, uint32_t side);
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_GAME_ICON_HPP

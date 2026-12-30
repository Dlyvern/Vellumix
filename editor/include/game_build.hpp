#ifndef VLX_EDITOR_GAME_BUILD_HPP
#define VLX_EDITOR_GAME_BUILD_HPP

#include "vellumix/platform/program_icon.hpp"

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor
{
    struct GameProgram
    {
        std::filesystem::path file;
        std::vector<std::string> libraries;
        std::vector<std::filesystem::path> scripts;
    };

    struct GameBuild
    {
        std::filesystem::path program;
        std::string error;
        std::string warning;
    };

    GameBuild prepareGame(const GameProgram& game, std::string_view name, const std::filesystem::path& folder);
    GameBuild buildGame(const GameProgram& game, std::string_view name, const std::filesystem::path& folder, std::span<const platform::IconPicture> icon = {});
} //namespace vlx::editor

#endif //VLX_EDITOR_GAME_BUILD_HPP

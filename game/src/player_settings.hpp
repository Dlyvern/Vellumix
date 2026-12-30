#ifndef VLX_GAME_PLAYER_SETTINGS_HPP
#define VLX_GAME_PLAYER_SETTINGS_HPP

#include "engine/settings/settings_file.hpp"
#include "engine/settings/settings_layers.hpp"

#include <filesystem>
#include <string>

namespace vlx::game
{
    engine::SettingsLayers openPlayerSettings(const std::string& gameName, engine::SettingsFile gameSettings, const std::filesystem::path& playerFile);
} //namespace vlx::game

#endif //VLX_GAME_PLAYER_SETTINGS_HPP

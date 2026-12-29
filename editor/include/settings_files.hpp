#ifndef VLX_EDITOR_SETTINGS_FILES_HPP
#define VLX_EDITOR_SETTINGS_FILES_HPP

#include "engine/settings/settings_layers.hpp"

#include <filesystem>

namespace vlx::editor
{
    engine::SettingsLayers openSettings(const std::filesystem::path& personFile, const std::filesystem::path& projectFile);
} //namespace vlx::editor

#endif //VLX_EDITOR_SETTINGS_FILES_HPP

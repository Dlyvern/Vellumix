#ifndef VLX_EDITOR_SETTINGS_JSON_HPP
#define VLX_EDITOR_SETTINGS_JSON_HPP

#include "editor_settings.hpp"

#include <nlohmann/json_fwd.hpp>

namespace vlx::editor
{
    nlohmann::json describeSettings(const EditorSettings& settings);
    void readSettings(const nlohmann::json& values, EditorSettings& settings);
} //namespace vlx::editor

#endif //VLX_EDITOR_SETTINGS_JSON_HPP

#ifndef VLX_EDITOR_SETTINGS_JSON_HPP
#define VLX_EDITOR_SETTINGS_JSON_HPP

#include "editor_settings.hpp"

#include <nlohmann/json_fwd.hpp>

#include <map>
#include <string>

namespace vlx::editor
{
    nlohmann::json describeSettings(const EditorSettings& settings);
    void readSettings(const nlohmann::json& values, EditorSettings& settings);
    nlohmann::json describeArguments(const std::map<std::string, std::string>& notes);
} //namespace vlx::editor

#endif //VLX_EDITOR_SETTINGS_JSON_HPP

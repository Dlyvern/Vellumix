#include "settings_json.hpp"

#include "tools/json_convert.hpp"

#include "engine/settings/setting.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>

namespace vlx::editor
{
    namespace
    {
        constexpr std::array<std::string_view, 16> k_views{"lit", "base_color", "normal", "roughness", "metallic", "occlusion", "cascades", "light_count", "emissive", "motion", "reflections", "mirror_rays", "bounced_light", "contact_shadows", "texture_detail", "local_exposure"};

        nlohmann::json toJson(const engine::SettingValue& value)
        {
            return std::visit([](const auto& content) -> nlohmann::json
            {
                if constexpr(std::is_same_v<decltype(content), const float&>)
                    return tools::toNumber(content);
                else
                    return content;
            }, value);
        }

        engine::SettingValue toSettingValue(const nlohmann::json& value, const engine::Setting& setting)
        {
            constexpr double k_largest = 1.0e15;

            if(value.is_boolean())
                return value.get<bool>();

            if(value.is_string())
                return value.get<std::string>();

            if(!value.is_number())
                throw std::invalid_argument(std::format("{} must be {}", setting.getName(), setting.describeAllowed()));

            if(setting.getType() == engine::Setting::Type::Whole)
                return static_cast<int64_t>(std::clamp(value.get<double>(), -k_largest, k_largest));

            return value.get<float>();
        }
    } //namespace

    nlohmann::json describeSettings(const EditorSettings& settings)
    {
        nlohmann::json values
        {
            {"view", k_views[static_cast<size_t>(settings.debugView)]},
            {"light_clustering", settings.lightClustering},
            {"show_probes", settings.probes.showProbes}
        };

        for(const engine::SettingSection& section : engine::getSettingSections())
            for(const engine::Setting& setting : section.settings)
                if(!setting.isLevel() && section.scope != engine::SettingScope::Game && section.scope != engine::SettingScope::Editor)
                    values[setting.getName()] = toJson(setting.read(settings));

        return values;
    }

    void readSettings(const nlohmann::json& values, EditorSettings& settings)
    {
        for(const engine::SettingSection& section : engine::getSettingSections())
        {
            for(const engine::Setting& setting : section.settings)
            {
                if(const auto found = values.find(setting.getName()); found != values.end() && !setting.isLevel())
                    setting.write(settings, toSettingValue(*found, setting));
            }
        }

        engine::AutoExposureSettings& autoExposure = settings.autoExposure;

        if(values.contains("exposure") && !values.contains("auto_exposure"))
            autoExposure.enabled = false;

        if(autoExposure.minimum > autoExposure.maximum)
            throw std::invalid_argument("exposure_min must not be above exposure_max");

        if(const auto view = values.find("view"); view != values.end())
        {
            const std::string name = view->get<std::string>();
            const auto found = std::find(k_views.begin(), k_views.end(), name);

            if(found == k_views.end())
                throw std::invalid_argument(std::format("\"{}\" is not a valid view", name));

            settings.debugView = static_cast<engine::DebugView>(found - k_views.begin());
        }

        settings.lightClustering = values.value("light_clustering", settings.lightClustering);
        settings.probes.showProbes = values.value("show_probes", settings.probes.showProbes);
    }

    nlohmann::json describeArguments(const std::map<std::string, std::string>& notes)
    {
        using Type = engine::Setting::Type;

        nlohmann::json arguments
        {
            {"view", {{"type", "string"}, {"enum", k_views}}},
            {"light_clustering", {{"type", "boolean"}}},
            {"show_probes", {{"type", "boolean"}}}
        };

        for(const engine::SettingSection& section : engine::getSettingSections())
        {
            for(const engine::Setting& setting : section.settings)
            {
                if(setting.isLevel() || section.scope == engine::SettingScope::Person || section.scope == engine::SettingScope::Game || section.scope == engine::SettingScope::Editor)
                    continue;

                nlohmann::json& argument = arguments[setting.getName()];
                argument["description"] = setting.getDescription();

                switch(setting.getType())
                {
                    case Type::Toggle: argument["type"] = "boolean"; break;
                    case Type::Whole: argument["type"] = "integer"; break;
                    case Type::Number: argument["type"] = "number"; break;
                    case Type::Option: argument["type"] = "string"; break;
                    case Type::Text: argument["type"] = "string"; break;
                    case Type::Size: argument["type"] = "string"; break;
                    case Type::Color: argument["type"] = "string"; break;
                }

                if(!setting.getOptions().empty())
                    argument["enum"] = setting.getOptions();
                else if(!setting.getChoices().empty())
                    argument["enum"] = setting.getChoices();
                else if(setting.getType() == Type::Whole || setting.getType() == Type::Number)
                    argument.update({{"minimum", tools::toNumber(setting.getMinimum())}, {"maximum", tools::toNumber(setting.getMaximum())}});
            }
        }

        for(const auto& [name, note] : notes)
            arguments.at(name)["description"] = note;

        return arguments;
    }
} //namespace vlx::editor

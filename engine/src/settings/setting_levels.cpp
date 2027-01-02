#include "engine/settings/setting_levels.hpp"

#include <algorithm>
#include <utility>

namespace vlx::engine
{
    const SettingLevels& SettingLevels::getDefault()
    {
        struct Line
        {
            std::string_view name;
            std::array<std::string_view, k_names.size()> values;
        };

        static constexpr std::array k_lines
        {
            Line{"upscaling", {"performance", "quality", "off", "off"}},
            Line{"render_scale", {"100", "100", "100", "100"}},
            Line{"model_detail", {"low", "normal", "high", "full"}},
            Line{"far_detail", {"high", "full", "full", "full"}},
            Line{"texture_quality", {"low", "normal", "high", "full"}},
            Line{"texture_streaming", {"on", "on", "on", "off"}},
            Line{"world_distance", {"50", "75", "100", "100"}},
            Line{"shadow_resolution", {"1024", "2048", "2048", "4096"}},
            Line{"shadow_detail", {"low", "normal", "high", "full"}},
            Line{"soft_sun_shadows", {"off", "", "", ""}},
            Line{"soft_sun_shadow_quality", {"low", "medium", "high", "high"}},
            Line{"contact_shadows", {"off", "", "", ""}},
            Line{"contact_shadow_quality", {"low", "medium", "high", "high"}},
            Line{"local_shadow_resolution", {"512", "512", "1024", "2048"}},
            Line{"probe_area_width", {"16", "", "", ""}},
            Line{"probe_area_height", {"8", "", "", ""}},
            Line{"probe_looks", {"4", "", "", ""}},
            Line{"probe_relights", {"256", "", "", ""}},
            Line{"probe_picture_memory", {"256", "", "", ""}},
            Line{"wind_shadow_quality", {"low", "medium", "high", "high"}},
            Line{"ambient_occlusion_quality", {"low", "medium", "high", "high"}},
            Line{"bounced_light", {"off", "", "", ""}},
            Line{"bounced_light_quality", {"low", "medium", "high", "high"}},
            Line{"reflections", {"off", "", "", ""}},
            Line{"reflection_quality", {"low", "medium", "high", "high"}},
            Line{"cloud_quality", {"low", "medium", "high", "high"}},
            Line{"fog_quality", {"low", "medium", "high", "high"}}
        };

        static const SettingLevels k_levels = []
        {
            SettingLevels levels;

            for(const Line& line : k_lines)
                for(size_t level = 0; level < line.values.size(); ++level)
                    if(!line.values[level].empty())
                        levels.set(level, line.name, getSetting(line.name).parse(line.values[level]));

            return levels;
        }();

        return k_levels;
    }

    void SettingLevels::set(size_t level, std::string_view name, SettingValue value)
    {
        m_values.at(level).insert_or_assign(std::string(name), std::move(value));
    }

    void SettingLevels::add(const SettingLevels& changes)
    {
        for(size_t level = 0; level < m_values.size(); ++level)
            for(const auto& [name, value] : changes.m_values[level])
                set(level, name, value);
    }

    const SettingValues& SettingLevels::getValues(size_t level) const
    {
        return m_values.at(level);
    }

    const SettingValue* SettingLevels::find(size_t level, std::string_view name) const
    {
        const SettingValues& values = m_values.at(level);
        const auto found = values.find(name);
        return found != values.end() ? &found->second : nullptr;
    }

    bool SettingLevels::isCurrent(size_t level, const Settings& settings) const
    {
        return std::ranges::all_of(m_values.at(level), [&](const auto& entry) { return getSetting(entry.first).read(settings) == entry.second; });
    }
} //namespace vlx::engine

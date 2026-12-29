#include "engine/settings/settings_layers.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace vlx::engine
{
    SettingsLayers::SettingsLayers(SettingsFile project, SettingsFile person) : m_project(std::move(project)), m_person(std::move(person))
    {

    }

    Settings SettingsLayers::getSettings(SettingsLayer upTo) const
    {
        const SettingLevels levels = getLevels();

        Settings settings;
        m_project.apply(settings, levels);

        if(upTo == SettingsLayer::Person)
            m_person.apply(settings, levels);

        settings.autoExposure.maximum = std::max(settings.autoExposure.minimum, settings.autoExposure.maximum);
        return settings;
    }

    SettingLevels SettingsLayers::getLevels() const
    {
        SettingLevels levels = SettingLevels::getDefault();
        levels.add(m_project.getLevels());
        return levels;
    }

    SettingsFile& SettingsLayers::getFile(SettingsLayer layer)
    {
        return layer == SettingsLayer::Project ? m_project : m_person;
    }

    const SettingsFile& SettingsLayers::getFile(SettingsLayer layer) const
    {
        return layer == SettingsLayer::Project ? m_project : m_person;
    }

    void SettingsLayers::set(SettingsLayer layer, std::string_view name, const SettingValue& value)
    {
        const Setting& setting = getSetting(name);
        const SettingValue limited = setting.limit(value);

        reset(layer, name);

        if(setting.isLevel() || setting.read(getSettings(layer)) != limited)
            getFile(layer).set(name, limited);
    }

    void SettingsLayers::reset(SettingsLayer layer, std::string_view name)
    {
        getFile(layer).reset(name);
    }

    void SettingsLayers::setLevel(SettingsLayer layer, std::optional<size_t> level)
    {
        for(const SettingSection& section : getSettingSections())
            for(const Setting& setting : section.settings)
                if(setting.isLevel())
                    reset(layer, setting.getName());

        const SettingLevels levels = getLevels();

        for(size_t i = 0; i < SettingLevels::k_names.size(); ++i)
            if(!level || *level == i)
                for(const auto& [name, value] : levels.getValues(i))
                    reset(layer, name);

        if(level)
            getFile(layer).set(SettingLevels::k_overall, std::string(SettingLevels::k_names.at(*level)));
    }

    bool SettingsLayers::hasOwnQuality(SettingsLayer layer) const
    {
        const SettingsFile& file = getFile(layer);
        const SettingLevels levels = getLevels();

        if(std::ranges::any_of(getSettingSections(), [&](const SettingSection& section) { return file.getLevel(section).has_value(); }))
            return true;

        for(size_t i = 0; i < SettingLevels::k_names.size(); ++i)
            for(const auto& [name, value] : levels.getValues(i))
                if(file.find(name))
                    return true;

        return false;
    }

    void SettingsLayers::save()
    {
        m_project.save();
        m_person.save();
    }
} //namespace vlx::engine

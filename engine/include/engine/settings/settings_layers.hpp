#ifndef VLX_ENGINE_SETTINGS_LAYERS_HPP
#define VLX_ENGINE_SETTINGS_LAYERS_HPP

#include "engine/settings/settings_file.hpp"

#include <cstddef>
#include <optional>
#include <string_view>

namespace vlx::engine
{
    class SettingsLayers
    {
    public:
        SettingsLayers(SettingsFile project, SettingsFile person);

        Settings getSettings(SettingsLayer upTo = SettingsLayer::Person) const;
        SettingLevels getLevels() const;

        SettingsFile& getFile(SettingsLayer layer);
        const SettingsFile& getFile(SettingsLayer layer) const;

        void set(SettingsLayer layer, std::string_view name, const SettingValue& value);
        void reset(SettingsLayer layer, std::string_view name);
        void setLevel(SettingsLayer layer, std::optional<size_t> level);
        bool hasOwnQuality(SettingsLayer layer) const;

        void save();

    private:
        SettingsFile m_project;
        SettingsFile m_person;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SETTINGS_LAYERS_HPP

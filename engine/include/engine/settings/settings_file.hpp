#ifndef VLX_ENGINE_SETTINGS_FILE_HPP
#define VLX_ENGINE_SETTINGS_FILE_HPP

#include "engine/settings/setting.hpp"
#include "engine/settings/setting_levels.hpp"

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::engine
{
    enum class SettingsLayer
    {
        Project,
        Person,
        Player
    };

    class SettingsFile
    {
    public:
        struct Problem
        {
            int line{0};
            std::string text;
        };

        SettingsFile(SettingsLayer layer, std::filesystem::path path, std::string explanation);

        void setDefaults(std::string owner, const Settings& defaults);

        void load();
        void create();
        void save();

        void parse(std::string_view text);
        std::string format() const;

        void set(std::string_view name, SettingValue value);
        void reset(std::string_view name);
        const SettingValue* find(std::string_view name) const;

        const SettingLevels& getLevels() const;
        std::optional<size_t> getLevel(const SettingSection& section) const;
        void apply(Settings& settings, const SettingLevels& levels) const;

        const std::vector<Problem>& getProblems() const;
        const std::filesystem::path& getPath() const;

    private:
        struct Section
        {
            std::string name;
            std::optional<size_t> level;
            bool known{true};
        };

        struct UnknownLine
        {
            std::string section;
            std::string name;
            std::string value;
        };

        static std::string_view strip(std::string_view line);

        void parseLine(std::string_view line, int number, Section& section);
        void parseSetting(std::string_view name, std::string_view text, int number, const Section& section);
        Section openSection(std::string_view name, int number);
        bool isAllowed(const SettingSection& section) const;
        std::string formatSetting(const Setting& setting) const;
        std::string formatLevels() const;
        void write() const;

        SettingsLayer m_layer;
        std::filesystem::path m_path;
        std::string m_explanation;
        std::string m_owner{"Vellumix"};
        Settings m_defaults;
        SettingValues m_values;
        SettingLevels m_levels;
        std::vector<UnknownLine> m_unknownLines;
        std::vector<Problem> m_problems;
        std::map<std::string, std::optional<SettingValue>, std::less<>> m_changes;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SETTINGS_FILE_HPP

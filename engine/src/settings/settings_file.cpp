#include "engine/settings/settings_file.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"

#include <algorithm>
#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        constexpr std::string_view k_default = "default";
        constexpr std::string_view k_levelSection = "level ";
    } //namespace

    SettingsFile::SettingsFile(SettingsLayer layer, std::filesystem::path path, std::string explanation) : m_layer(layer), m_path(std::move(path)), m_explanation(std::move(explanation))
    {

    }

    void SettingsFile::setDefaults(std::string owner, const Settings& defaults)
    {
        m_owner = std::move(owner);
        m_defaults = defaults;
    }

    void SettingsFile::load()
    {
        std::error_code error;

        if(m_path.empty() || !std::filesystem::exists(m_path, error))
        {
            parse({});
            return;
        }

        std::ifstream stream(m_path);

        if(!stream)
        {
            VLX_WARN("{} could not be opened, using the default settings", core::toUtf8(m_path));
            return;
        }

        parse(std::string(std::istreambuf_iterator<char>(stream), {}));

        for(const Problem& problem : m_problems)
            VLX_WARN("{}, line {}: {}", core::toUtf8(m_path), problem.line, problem.text);
    }

    void SettingsFile::create()
    {
        std::error_code error;

        if(!m_path.empty() && !std::filesystem::exists(m_path, error) && !error)
            write();
    }

    void SettingsFile::save()
    {
        if(m_changes.empty() || m_path.empty())
            return;

        load();

        for(auto& [name, value] : std::exchange(m_changes, {}))
        {
            if(value)
                m_values.insert_or_assign(name, std::move(*value));
            else
                m_values.erase(name);
        }

        write();
    }

    void SettingsFile::parse(std::string_view text)
    {
        constexpr std::string_view k_byteOrderMark = "\xEF\xBB\xBF";

        m_values.clear();
        m_levels = {};
        m_unknownLines.clear();
        m_problems.clear();

        if(text.starts_with(k_byteOrderMark))
            text.remove_prefix(k_byteOrderMark.size());

        Section section;

        for(int number = 1; !text.empty(); ++number)
        {
            const size_t end = std::min(text.find('\n'), text.size());
            parseLine(strip(text.substr(0, end)), number, section);
            text.remove_prefix(std::min(end + 1, text.size()));
        }
    }

    std::string_view SettingsFile::strip(std::string_view line)
    {
        constexpr std::string_view k_space = " \t\r";

        line = line.substr(0, line.find(';'));
        line.remove_prefix(std::min(line.find_first_not_of(k_space), line.size()));
        return line.substr(0, line.find_last_not_of(k_space) + 1);
    }

    void SettingsFile::parseLine(std::string_view line, int number, Section& section)
    {
        if(line.empty() || line.starts_with('#'))
            return;

        if(line.starts_with('['))
        {
            section = openSection(strip(line.substr(1, line.find(']') - 1)), number);
            return;
        }

        const size_t equals = line.find('=');

        if(equals == std::string_view::npos)
        {
            m_problems.push_back({number, std::format("\"{}\" has no =, the line is ignored", line)});
            return;
        }

        parseSetting(strip(line.substr(0, equals)), strip(line.substr(equals + 1)), number, section);
    }

    SettingsFile::Section SettingsFile::openSection(std::string_view name, int number)
    {
        Section section{std::string(name)};
        const std::string word = core::toLower(section.name);

        if(!word.starts_with(k_levelSection))
            return section;

        const auto level = std::ranges::find(SettingLevels::k_names, strip(std::string_view(word).substr(k_levelSection.size())));

        if(m_layer == SettingsLayer::Project && level != SettingLevels::k_names.end())
        {
            section.level = static_cast<size_t>(level - SettingLevels::k_names.begin());
            return section;
        }

        section.known = false;
        m_problems.push_back({number, m_layer == SettingsLayer::Project ? std::format("[{}] must be Level low, Level medium, Level high or Level ultra, its lines are ignored", name) : std::format("[{}] works only in the settings of a project, its lines are ignored", name)});
        return section;
    }

    void SettingsFile::parseSetting(std::string_view name, std::string_view text, int number, const Section& section)
    {
        const std::string word = core::toLower(std::string(name));
        const SettingSection* place = section.known ? findSettingSection(word) : nullptr;
        const bool allowed = place && isAllowed(*place) && (!section.level || (place->scope == SettingScope::Everywhere && !getSetting(word).isLevel()));

        if(!allowed)
        {
            m_unknownLines.push_back({section.name, std::string(name), std::string(text)});

            if(!place && section.known)
                m_problems.push_back({number, std::format("There is no setting \"{}\", the line is ignored", name)});
            else if(place && section.level)
                m_problems.push_back({number, std::format("{} can not be part of a level, the line is ignored", name)});
            else if(place && place->scope == SettingScope::Editor)
                m_problems.push_back({number, std::format("{} works only in the settings of the editor, the line is ignored", name)});
            else if(place)
                m_problems.push_back({number, std::format("{} works only in the settings of {}, the line is ignored", name, m_layer == SettingsLayer::Project ? "a person" : "a project")});

            return;
        }

        if(core::toLower(std::string(text)) == k_default)
            return;

        const Setting& setting = getSetting(word);

        try
        {
            const SettingValue value = setting.parse(text);
            const SettingValue limited = setting.limit(value);

            if(limited != value)
                m_problems.push_back({number, std::format("{} must be {}, using {} instead of {}", word, setting.describeAllowed(), setting.format(limited), text)});

            if(section.level)
                m_levels.set(*section.level, word, limited);
            else
                m_values.insert_or_assign(word, limited);
        }
        catch(const std::invalid_argument& problem)
        {
            m_problems.push_back({number, std::format("{}, using the default", problem.what())});
        }
    }

    bool SettingsFile::isAllowed(const SettingSection& section) const
    {
        switch(section.scope)
        {
            case SettingScope::Everywhere: return true;
            case SettingScope::Person: return m_layer != SettingsLayer::Project;
            case SettingScope::Project: return m_layer == SettingsLayer::Project;
            case SettingScope::Game: return m_layer != SettingsLayer::Person;
            case SettingScope::Editor: return m_layer == SettingsLayer::Person;
        }

        return false;
    }

    std::string SettingsFile::format() const
    {
        std::string text = m_explanation;

        for(const SettingSection& section : getSettingSections())
        {
            if(!isAllowed(section))
                continue;

            text += std::format("\n[{}]\n", section.name);

            for(const Setting& setting : section.settings)
                text += formatSetting(setting);
        }

        if(m_layer == SettingsLayer::Project)
            text += formatLevels();

        if(!m_unknownLines.empty())
            text += "\n; Lines that Vellumix does not know. They have no effect.\n";

        for(size_t i = 0; i < m_unknownLines.size(); ++i)
        {
            const UnknownLine& line = m_unknownLines[i];

            if(i == 0 || line.section != m_unknownLines[i - 1].section)
                text += std::format("[{}]\n", line.section);

            text += std::format("{} = {}\n", line.name, line.value);
        }

        return text;
    }

    std::string SettingsFile::formatSetting(const Setting& setting) const
    {
        const SettingValue* value = find(setting.getName());
        const std::string normal = setting.isLevel() ? "" : std::format(" {} uses {}.", m_owner, setting.format(setting.read(m_defaults)));
        return std::format("\n; {}\n; Choose {}.{}\n{} = {}\n", setting.getDescription(), setting.describeAllowed(), normal, setting.getName(), value ? setting.format(*value) : k_default);
    }

    std::string SettingsFile::formatLevels() const
    {
        std::string text = "\n; What the levels low, medium, high and ultra mean in this game.\n; Every setting from [Picture] to [Sky and fog] can be added to a level.\n";

        for(size_t level = 0; level < SettingLevels::k_names.size(); ++level)
        {
            const SettingValues& normal = SettingLevels::getDefault().getValues(level);
            const SettingValues& own = m_levels.getValues(level);

            text += std::format("\n[Level {}]\n", SettingLevels::k_names[level]);

            for(const auto& [name, value] : normal)
            {
                const auto found = own.find(name);
                const Setting& setting = getSetting(name);
                text += std::format("\n; Vellumix uses {}.\n{} = {}\n", setting.format(value), name, found != own.end() ? setting.format(found->second) : k_default);
            }

            for(const auto& [name, value] : own)
                if(!normal.contains(name))
                    text += std::format("\n{} = {}\n", name, getSetting(name).format(value));
        }

        return text;
    }

    void SettingsFile::write() const
    {
        std::error_code error;
        std::filesystem::create_directories(m_path.parent_path(), error);

        std::filesystem::path temporary = m_path;
        temporary += ".tmp";

        std::ofstream stream(temporary);
        stream << format();
        stream.close();

        if(stream)
            std::filesystem::rename(temporary, m_path, error);

        if(!stream || error)
            VLX_WARN("The settings could not be saved to {}", core::toUtf8(m_path));
    }

    void SettingsFile::set(std::string_view name, SettingValue value)
    {
        const SettingValue limited = getSetting(name).limit(value);
        m_values.insert_or_assign(std::string(name), limited);
        m_changes.insert_or_assign(std::string(name), limited);
    }

    void SettingsFile::reset(std::string_view name)
    {
        if(const auto found = m_values.find(name); found != m_values.end())
        {
            m_values.erase(found);
            m_changes.insert_or_assign(std::string(name), std::nullopt);
        }
    }

    const SettingValue* SettingsFile::find(std::string_view name) const
    {
        const auto found = m_values.find(name);
        return found != m_values.end() ? &found->second : nullptr;
    }

    const SettingLevels& SettingsFile::getLevels() const
    {
        return m_levels;
    }

    std::optional<size_t> SettingsFile::getLevel(const SettingSection& section) const
    {
        const SettingValue* word = find(section.level);

        if(!word)
            word = find(SettingLevels::k_overall);

        if(!word)
            return std::nullopt;

        return static_cast<size_t>(std::ranges::find(SettingLevels::k_names, std::get<std::string>(*word)) - SettingLevels::k_names.begin());
    }

    void SettingsFile::apply(Settings& settings, const SettingLevels& levels) const
    {
        for(const SettingSection& section : getSettingSections())
        {
            const std::optional<size_t> level = section.scope == SettingScope::Everywhere ? getLevel(section) : std::nullopt;

            for(const Setting& setting : section.settings)
            {
                if(setting.isLevel())
                    continue;

                const SettingValue* value = find(setting.getName());

                if(!value && level)
                    value = levels.find(*level, setting.getName());

                if(value)
                    setting.write(settings, *value);
            }
        }
    }

    const std::vector<SettingsFile::Problem>& SettingsFile::getProblems() const
    {
        return m_problems;
    }

    const std::filesystem::path& SettingsFile::getPath() const
    {
        return m_path;
    }
} //namespace vlx::engine

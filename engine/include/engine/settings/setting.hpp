#ifndef VLX_ENGINE_SETTING_HPP
#define VLX_ENGINE_SETTING_HPP

#include "engine/settings/settings.hpp"

#include "vellumix/gpu/texture.hpp"
#include "vellumix/math/math.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace vlx::engine
{
    using SettingValue = std::variant<bool, int64_t, float, std::string>;
    using SettingValues = std::map<std::string, SettingValue, std::less<>>;

    class Setting
    {
    public:
        enum class Type
        {
            Toggle,
            Whole,
            Number,
            Option,
            Text,
            Size,
            Color
        };

        template<typename Field>
        static Setting toggle(std::string name, Field field, std::string description);

        template<typename Field>
        static Setting range(std::string name, float minimum, float maximum, Field field, std::string description);

        template<typename Field>
        static Setting oneOf(std::string name, std::vector<int64_t> choices, Field field, std::string description);

        template<typename Field>
        static Setting options(std::string name, std::vector<std::string> options, Field field, std::string description);

        template<typename Field>
        static Setting text(std::string name, Field field, std::string description);

        template<typename Field>
        static Setting size(std::string name, uint32_t smallestSide, uint32_t largestSide, Field field, std::string description);

        template<typename Field>
        static Setting color(std::string name, Field field, std::string description);

        static Setting level(std::string name, std::string description);

        const std::string& getName() const;
        const std::string& getDescription() const;
        Type getType() const;
        float getMinimum() const;
        float getMaximum() const;
        const std::vector<int64_t>& getChoices() const;
        const std::vector<std::string>& getOptions() const;
        bool isLevel() const;
        std::string describeAllowed() const;

        SettingValue read(const Settings& settings) const;
        void write(Settings& settings, const SettingValue& value) const;

        SettingValue limit(const SettingValue& value) const;
        SettingValue parse(std::string_view text) const;
        std::string format(const SettingValue& value) const;

        static std::string formatColor(const math::Vec3& linear);
        static std::optional<math::Vec3> readColor(std::string_view text);

    private:
        Setting(std::string name, Type type, std::string description);

        template<typename Stored, typename Field>
        void connect(Field field);

        static std::string formatSize(gpu::Extent2D size);
        static std::optional<gpu::Extent2D> readSize(std::string_view text);
        [[noreturn]] void refuse(std::string_view text) const;

        std::string m_name;
        std::string m_description;
        Type m_type{Type::Toggle};
        float m_minimum{0.0f};
        float m_maximum{0.0f};
        std::vector<int64_t> m_choices;
        std::vector<std::string> m_options;
        std::function<SettingValue(const Settings&)> m_read;
        std::function<void(Settings&, const SettingValue&)> m_write;
    };

    enum class SettingScope
    {
        Everywhere,
        Person,
        Project,
        Game,
        Editor
    };

    struct SettingSection
    {
        std::string name;
        SettingScope scope{SettingScope::Everywhere};
        std::string level;
        std::vector<Setting> settings;
    };

    const std::vector<SettingSection>& getSettingSections();
    const SettingSection* findSettingSection(std::string_view settingName);
    const Setting* findSetting(std::string_view name);
    const Setting& getSetting(std::string_view name);

    template<typename Stored, typename Field>
    void Setting::connect(Field field)
    {
        using Value = std::remove_cvref_t<decltype(field(std::declval<Settings&>()))>;

        m_read = [field](const Settings& settings) -> SettingValue { return static_cast<Stored>(field(settings)); };
        m_write = [field](Settings& settings, const SettingValue& value) { field(settings) = static_cast<Value>(std::get<Stored>(value)); };
    }

    template<typename Field>
    Setting Setting::toggle(std::string name, Field field, std::string description)
    {
        Setting setting(std::move(name), Type::Toggle, std::move(description));
        setting.connect<bool>(field);
        return setting;
    }

    template<typename Field>
    Setting Setting::range(std::string name, float minimum, float maximum, Field field, std::string description)
    {
        using Value = std::remove_cvref_t<decltype(field(std::declval<Settings&>()))>;
        constexpr bool k_whole = std::is_integral_v<Value>;

        Setting setting(std::move(name), k_whole ? Type::Whole : Type::Number, std::move(description));
        setting.m_minimum = minimum;
        setting.m_maximum = maximum;
        setting.connect<std::conditional_t<k_whole, int64_t, float>>(field);
        return setting;
    }

    template<typename Field>
    Setting Setting::oneOf(std::string name, std::vector<int64_t> choices, Field field, std::string description)
    {
        Setting setting(std::move(name), Type::Whole, std::move(description));
        setting.m_minimum = static_cast<float>(choices.front());
        setting.m_maximum = static_cast<float>(choices.back());
        setting.m_choices = std::move(choices);
        setting.connect<int64_t>(field);
        return setting;
    }

    template<typename Field>
    Setting Setting::options(std::string name, std::vector<std::string> options, Field field, std::string description)
    {
        using Value = std::remove_cvref_t<decltype(field(std::declval<Settings&>()))>;

        Setting setting(std::move(name), Type::Option, std::move(description));
        setting.m_options = std::move(options);
        setting.m_read = [field, names = setting.m_options](const Settings& settings) -> SettingValue { return names.at(static_cast<size_t>(field(settings))); };
        setting.m_write = [field, names = setting.m_options](Settings& settings, const SettingValue& value)
        {
            for(size_t i = 0; i < names.size(); ++i)
                if(names[i] == std::get<std::string>(value))
                    field(settings) = static_cast<Value>(i);
        };
        return setting;
    }

    template<typename Field>
    Setting Setting::text(std::string name, Field field, std::string description)
    {
        Setting setting(std::move(name), Type::Text, std::move(description));
        setting.connect<std::string>(field);
        return setting;
    }

    template<typename Field>
    Setting Setting::size(std::string name, uint32_t smallestSide, uint32_t largestSide, Field field, std::string description)
    {
        Setting setting(std::move(name), Type::Size, std::move(description));
        setting.m_minimum = static_cast<float>(smallestSide);
        setting.m_maximum = static_cast<float>(largestSide);
        setting.m_read = [field](const Settings& settings) -> SettingValue { return formatSize(field(settings)); };
        setting.m_write = [field](Settings& settings, const SettingValue& value) { field(settings) = readSize(std::get<std::string>(value)).value(); };
        return setting;
    }

    template<typename Field>
    Setting Setting::color(std::string name, Field field, std::string description)
    {
        Setting setting(std::move(name), Type::Color, std::move(description));
        setting.m_read = [field](const Settings& settings) -> SettingValue { return formatColor(field(settings)); };
        setting.m_write = [field](Settings& settings, const SettingValue& value) { field(settings) = readColor(std::get<std::string>(value)).value(); };
        return setting;
    }
} //namespace vlx::engine

#endif //VLX_ENGINE_SETTING_HPP

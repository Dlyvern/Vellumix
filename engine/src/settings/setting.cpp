#include "engine/settings/setting.hpp"

#include "engine/settings/setting_levels.hpp"
#include "engine/srgb.hpp"

#include "vellumix/core/text.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <stdexcept>
#include <system_error>

namespace vlx::engine
{
    namespace
    {
        constexpr std::string_view k_automatic = "auto";

        std::string formatNumber(float value)
        {
            std::array<char, 64> text;
            const auto [end, error] = std::to_chars(text.data(), text.data() + text.size(), value, std::chars_format::fixed);
            return error == std::errc{} ? std::string(text.data(), end) : std::format("{}", value);
        }

        std::string joinWithOr(const std::vector<std::string>& words)
        {
            std::string text;

            for(size_t i = 0; i < words.size(); ++i)
            {
                if(i > 0)
                    text += i + 1 == words.size() ? " or " : ", ";

                text += words[i];
            }

            return text;
        }

        template<typename T>
        bool contains(const std::vector<T>& values, const T& value)
        {
            return std::ranges::find(values, value) != values.end();
        }

        template<typename T>
        bool readNumber(std::string_view text, T& value)
        {
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
            return error == std::errc{} && end == text.data() + text.size();
        }
    } //namespace

    Setting::Setting(std::string name, Type type, std::string description) : m_name(std::move(name)), m_description(std::move(description)), m_type(type)
    {

    }

    Setting Setting::level(std::string name, std::string description)
    {
        Setting setting(std::move(name), Type::Option, std::move(description));
        setting.m_options.assign(SettingLevels::k_names.begin(), SettingLevels::k_names.end());
        return setting;
    }

    const std::string& Setting::getName() const
    {
        return m_name;
    }

    const std::string& Setting::getDescription() const
    {
        return m_description;
    }

    Setting::Type Setting::getType() const
    {
        return m_type;
    }

    float Setting::getMinimum() const
    {
        return m_minimum;
    }

    float Setting::getMaximum() const
    {
        return m_maximum;
    }

    const std::vector<int64_t>& Setting::getChoices() const
    {
        return m_choices;
    }

    const std::vector<std::string>& Setting::getOptions() const
    {
        return m_options;
    }

    bool Setting::isLevel() const
    {
        return !m_read;
    }

    std::string Setting::describeAllowed() const
    {
        if(!m_choices.empty())
        {
            std::vector<std::string> words;

            for(const int64_t choice : m_choices)
                words.push_back(std::to_string(choice));

            return joinWithOr(words);
        }

        switch(m_type)
        {
            case Type::Toggle: return "on or off";
            case Type::Whole: return std::format("a whole number from {} to {}", formatNumber(m_minimum), formatNumber(m_maximum));
            case Type::Number: return std::format("a number from {} to {}", formatNumber(m_minimum), formatNumber(m_maximum));
            case Type::Option: return joinWithOr(m_options);
            case Type::Text: return std::format("{} or a name", k_automatic);
            case Type::Size: return std::format("a width and a height like 1920x1080, each from {} to {}", formatNumber(m_minimum), formatNumber(m_maximum));
            case Type::Color: return "a color like #ffc080";
        }

        return {};
    }

    SettingValue Setting::read(const Settings& settings) const
    {
        return m_read(settings);
    }

    void Setting::write(Settings& settings, const SettingValue& value) const
    {
        m_write(settings, limit(value));
    }

    SettingValue Setting::limit(const SettingValue& value) const
    {
        switch(m_type)
        {
            case Type::Toggle:
            {
                if(std::holds_alternative<bool>(value))
                    return value;

                break;
            }

            case Type::Whole:
            {
                const int64_t* number = std::get_if<int64_t>(&value);

                if(!number)
                    break;

                if(m_choices.empty())
                    return std::clamp(*number, static_cast<int64_t>(m_minimum), static_cast<int64_t>(m_maximum));

                if(contains(m_choices, *number))
                    return value;

                break;
            }

            case Type::Number:
            {
                if(const float* number = std::get_if<float>(&value); number && std::isfinite(*number))
                    return std::clamp(*number, m_minimum, m_maximum);

                break;
            }

            case Type::Option:
            {
                if(const std::string* word = std::get_if<std::string>(&value); word && contains(m_options, *word))
                    return value;

                break;
            }

            case Type::Text:
            {
                if(std::holds_alternative<std::string>(value))
                    return value;

                break;
            }

            case Type::Size:
            {
                const std::string* text = std::get_if<std::string>(&value);
                const std::optional<gpu::Extent2D> size = text ? readSize(*text) : std::nullopt;

                if(!size)
                    break;

                const uint32_t smallest = static_cast<uint32_t>(m_minimum);
                const uint32_t largest = static_cast<uint32_t>(m_maximum);
                return formatSize({std::clamp(size->width, smallest, largest), std::clamp(size->height, smallest, largest)});
            }

            case Type::Color:
            {
                const std::string* text = std::get_if<std::string>(&value);

                if(const std::optional<math::Vec3> color = text ? readColor(*text) : std::nullopt)
                    return formatColor(*color);

                break;
            }
        }

        refuse(format(value));
    }

    SettingValue Setting::parse(std::string_view text) const
    {
        const std::string word = core::toLower(std::string(text));

        switch(m_type)
        {
            case Type::Toggle:
            {
                if(word == "on" || word == "true" || word == "yes" || word == "1")
                    return true;

                if(word == "off" || word == "false" || word == "no" || word == "0")
                    return false;

                break;
            }

            case Type::Whole:
            {
                if(int64_t number = 0; readNumber(text, number) && (m_choices.empty() || contains(m_choices, number)))
                    return number;

                break;
            }

            case Type::Number:
            {
                if(float number = 0.0f; readNumber(text, number) && std::isfinite(number))
                    return number;

                break;
            }

            case Type::Option:
            {
                if(contains(m_options, word))
                    return word;

                break;
            }

            case Type::Text: return word == k_automatic ? std::string() : std::string(text);

            case Type::Size:
            {
                if(const std::optional<gpu::Extent2D> size = readSize(word))
                    return formatSize(*size);

                break;
            }

            case Type::Color:
            {
                if(const std::optional<math::Vec3> color = readColor(word))
                    return formatColor(*color);

                break;
            }
        }

        refuse(text);
    }

    std::string Setting::format(const SettingValue& value) const
    {
        if(const bool* on = std::get_if<bool>(&value))
            return *on ? "on" : "off";

        if(const int64_t* number = std::get_if<int64_t>(&value))
            return std::to_string(*number);

        if(const float* number = std::get_if<float>(&value))
            return formatNumber(*number);

        const std::string& text = std::get<std::string>(value);
        return text.empty() ? std::string(k_automatic) : text;
    }

    std::string Setting::formatColor(const math::Vec3& linear)
    {
        const auto convert = [](float channel) { return static_cast<uint32_t>(std::lround(std::clamp(linearToSrgb(channel), 0.0f, 1.0f) * 255.0f)); };

        return std::format("#{:02x}{:02x}{:02x}", convert(linear.x), convert(linear.y), convert(linear.z));
    }

    std::optional<math::Vec3> Setting::readColor(std::string_view text)
    {
        constexpr size_t k_digits = 6;
        constexpr int k_hexadecimal = 16;

        if(text.starts_with('#'))
            text.remove_prefix(1);

        uint32_t rgb = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), rgb, k_hexadecimal);

        if(text.size() != k_digits || error != std::errc{} || end != text.data() + text.size())
            return std::nullopt;

        const auto convert = [rgb](uint32_t shift) { return srgbToLinear(static_cast<float>(rgb >> shift & 0xFFu) / 255.0f); };

        return math::Vec3(convert(16), convert(8), convert(0));
    }

    std::string Setting::formatSize(gpu::Extent2D size)
    {
        return std::format("{}x{}", size.width, size.height);
    }

    std::optional<gpu::Extent2D> Setting::readSize(std::string_view text)
    {
        const size_t middle = std::min(text.find('x'), text.size());
        const std::string_view width = core::trim(text.substr(0, middle));
        const std::string_view height = core::trim(text.substr(std::min(middle + 1, text.size())));

        gpu::Extent2D size;

        if(readNumber(width, size.width) && readNumber(height, size.height))
            return size;

        return std::nullopt;
    }

    void Setting::refuse(std::string_view text) const
    {
        throw std::invalid_argument(std::format("{} must be {}, not \"{}\"", m_name, describeAllowed(), text));
    }
} //namespace vlx::engine

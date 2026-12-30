#include "number_text.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <format>
#include <system_error>

namespace vlx::ui
{
    static std::string_view trim(std::string_view text)
    {
        const size_t first = text.find_first_not_of(' ');

        if(first == std::string_view::npos)
            return {};

        return text.substr(first, text.find_last_not_of(' ') - first + 1);
    }

    float roundTo(float value, int decimals)
    {
        const double scale = std::pow(10.0, decimals);
        return static_cast<float>(std::round(value * scale) / scale);
    }

    std::string writeNumber(float value, int decimals)
    {
        const float rounded = roundTo(value, decimals);
        return std::format("{:.{}f}", rounded == 0.0f ? 0.0f : rounded, decimals);
    }

    std::optional<float> readNumber(std::string_view typed, std::string_view suffix)
    {
        std::string_view text = trim(typed);
        suffix = trim(suffix);

        if(!suffix.empty() && text.ends_with(suffix))
            text = trim(text.substr(0, text.size() - suffix.size()));

        if(text.starts_with('+'))
            text.remove_prefix(1);

        std::string number(text);
        std::ranges::replace(number, ',', '.');

        float value = 0.0f;
        const char* end = number.data() + number.size();
        const auto [stop, error] = std::from_chars(number.data(), end, value);

        if(error != std::errc{} || stop != end || !std::isfinite(value))
            return std::nullopt;

        return value;
    }
} //namespace vlx::ui

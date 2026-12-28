#include "json_number.hpp"

#include <array>
#include <charconv>

namespace vlx::engine
{
    double toNumber(float value)
    {
        std::array<char, 64> text;
        const auto [end, error] = std::to_chars(text.data(), text.data() + text.size(), value);

        double number = value;
        std::from_chars(text.data(), end, number);
        return number;
    }
} //namespace vlx::engine

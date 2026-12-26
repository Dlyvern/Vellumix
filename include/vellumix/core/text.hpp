#ifndef VLX_CORE_TEXT_HPP
#define VLX_CORE_TEXT_HPP

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>

namespace vlx::core
{
    inline char toLower(char character)
    {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    }

    inline std::string toLower(std::string text)
    {
        for(char& character : text)
            character = toLower(character);

        return text;
    }

    inline bool containsIgnoreCase(std::string_view text, std::string_view pattern)
    {
        if(pattern.empty())
            return true;

        const auto it = std::search(text.begin(), text.end(), pattern.begin(), pattern.end(), [](char a, char b)
        {
            return toLower(a) == toLower(b);
        });

        return it != text.end();
    }
} //namespace vlx::core

#endif //VLX_CORE_TEXT_HPP

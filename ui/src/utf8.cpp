#include "utf8.hpp"

#include <cstddef>
#include <cstdint>

namespace vlx::ui
{
    namespace
    {
        constexpr char32_t k_invalidCharacter = 0xFFFD;
    } //namespace

    char32_t takeCharacter(std::string_view& text)
    {
        if(text.empty())
            return k_invalidCharacter;

        const auto first = static_cast<uint8_t>(text[0]);
        size_t length = 0;
        char32_t character = 0;

        if(first < 0x80)
        {
            length = 1;
            character = first;
        }
        else if((first & 0xE0) == 0xC0)
        {
            length = 2;
            character = first & 0x1F;
        }
        else if((first & 0xF0) == 0xE0)
        {
            length = 3;
            character = first & 0x0F;
        }
        else if((first & 0xF8) == 0xF0)
        {
            length = 4;
            character = first & 0x07;
        }

        if(length == 0)
        {
            text.remove_prefix(1);
            return k_invalidCharacter;
        }

        for(size_t i = 1; i < length; ++i)
        {
            if(i >= text.size() || (static_cast<uint8_t>(text[i]) & 0xC0) != 0x80)
            {
                text.remove_prefix(i);
                return k_invalidCharacter;
            }

            character = (character << 6) | (static_cast<uint8_t>(text[i]) & 0x3F);
        }

        text.remove_prefix(length);
        return character;
    }

    void appendCharacter(std::string& text, char32_t character)
    {
        if(character < 0x80)
        {
            text += static_cast<char>(character);
        }
        else if(character < 0x800)
        {
            text += static_cast<char>(0xC0 | (character >> 6));
            text += static_cast<char>(0x80 | (character & 0x3F));
        }
        else if(character < 0x10000)
        {
            text += static_cast<char>(0xE0 | (character >> 12));
            text += static_cast<char>(0x80 | ((character >> 6) & 0x3F));
            text += static_cast<char>(0x80 | (character & 0x3F));
        }
        else
        {
            text += static_cast<char>(0xF0 | (character >> 18));
            text += static_cast<char>(0x80 | ((character >> 12) & 0x3F));
            text += static_cast<char>(0x80 | ((character >> 6) & 0x3F));
            text += static_cast<char>(0x80 | (character & 0x3F));
        }
    }
} //namespace vlx::ui

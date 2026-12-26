#include "shorten.hpp"

#include "utf8.hpp"

#include "vellumix/ui/font.hpp"

#include <algorithm>

namespace vlx::ui
{
    namespace
    {
        constexpr std::string_view k_ellipsis = "\xE2\x80\xA6";
    } //namespace

    std::string shorten(const Font& font, std::string_view text, float width, Elide elide)
    {
        const float textWidth = font.measure(text).x;

        if(elide == Elide::None || textWidth <= width)
            return std::string(text);

        const float limit = std::max(width - font.measure(k_ellipsis).x, 0.0f);
        std::string_view rest = text;
        float taken = 0.0f;

        while(!rest.empty())
        {
            std::string_view next = rest;
            const float advance = font.getGlyph(takeCharacter(next)).advance;

            if(elide == Elide::End && taken + advance > limit)
                break;

            if(elide == Elide::Start && textWidth - taken <= limit)
                break;

            taken += advance;
            rest = next;
        }

        if(elide == Elide::Start)
            return std::string(k_ellipsis) + std::string(rest);

        return std::string(text.substr(0, text.size() - rest.size())) + std::string(k_ellipsis);
    }
} //namespace vlx::ui

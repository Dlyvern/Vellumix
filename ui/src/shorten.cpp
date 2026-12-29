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
        std::string result;
        float startWidth = 0.0f;

        if(elide != Elide::Start)
        {
            const float startLimit = elide == Elide::Middle ? limit * 0.5f : limit;

            while(!rest.empty())
            {
                std::string_view next = rest;
                const float advance = font.getGlyph(takeCharacter(next)).advance;

                if(startWidth + advance > startLimit)
                    break;

                startWidth += advance;
                rest = next;
            }

            result = text.substr(0, text.size() - rest.size());
        }

        result += k_ellipsis;

        if(elide == Elide::End)
            return result;

        float restWidth = textWidth - startWidth;

        while(!rest.empty() && startWidth + restWidth > limit)
            restWidth -= font.getGlyph(takeCharacter(rest)).advance;

        result += rest;
        return result;
    }
} //namespace vlx::ui

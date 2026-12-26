#ifndef VLX_UI_SHORTEN_HPP
#define VLX_UI_SHORTEN_HPP

#include "vellumix/ui/label.hpp"

#include <string>
#include <string_view>

namespace vlx::ui
{
    std::string shorten(const Font& font, std::string_view text, float width, Elide elide);
} //namespace vlx::ui

#endif //VLX_UI_SHORTEN_HPP

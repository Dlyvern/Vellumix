#ifndef VLX_UI_UTF8_HPP
#define VLX_UI_UTF8_HPP

#include <string>
#include <string_view>

namespace vlx::ui
{
    char32_t takeCharacter(std::string_view& text);
    void appendCharacter(std::string& text, char32_t character);
} //namespace vlx::ui

#endif //VLX_UI_UTF8_HPP

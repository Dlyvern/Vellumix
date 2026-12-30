#ifndef VLX_UI_NUMBER_TEXT_HPP
#define VLX_UI_NUMBER_TEXT_HPP

#include <optional>
#include <string>
#include <string_view>

namespace vlx::ui
{
    float roundTo(float value, int decimals);
    std::string writeNumber(float value, int decimals);
    std::optional<float> readNumber(std::string_view typed, std::string_view suffix = {});
} //namespace vlx::ui

#endif //VLX_UI_NUMBER_TEXT_HPP

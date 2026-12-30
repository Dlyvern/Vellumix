#include "engine/assets/file_name.hpp"

#include "vellumix/core/text.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

namespace vlx::engine::assets
{
    std::string toFileName(std::string_view name)
    {
        constexpr std::string_view k_forbidden = "<>:\"|?*/\\";
        constexpr std::array<std::string_view, 6> k_reserved{"con", "prn", "aux", "nul", "com", "lpt"};
        constexpr size_t k_firstNumbered = 4;

        std::string result(name);
        std::ranges::replace_if(result, [k_forbidden](char character) { return k_forbidden.find(character) != std::string_view::npos || static_cast<unsigned char>(character) < ' '; }, '_');

        result.erase(0, std::min(result.find_first_not_of(' '), result.size()));
        result.erase(result.find_last_not_of(". ") + 1);

        const std::string stem = core::toLower(result.substr(0, result.find('.')));

        for(size_t i = 0; i < k_reserved.size(); ++i)
        {
            const bool isNumbered = i >= k_firstNumbered && stem.size() == 4 && stem.back() >= '0' && stem.back() <= '9';

            if(stem == k_reserved[i] ? i < k_firstNumbered : isNumbered && stem.starts_with(k_reserved[i]))
                return "_" + result;
        }

        return result;
    }
} //namespace vlx::engine::assets

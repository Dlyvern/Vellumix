#ifndef VLX_CORE_PATH_HPP
#define VLX_CORE_PATH_HPP

#include <filesystem>
#include <string>
#include <string_view>

namespace vlx::core
{
    inline std::string toUtf8(const std::filesystem::path& path)
    {
        const std::u8string text = path.u8string();
        return {text.begin(), text.end()};
    }

    inline std::filesystem::path fromUtf8(std::string_view text)
    {
        return std::u8string(text.begin(), text.end());
    }
} //namespace vlx::core

#endif //VLX_CORE_PATH_HPP

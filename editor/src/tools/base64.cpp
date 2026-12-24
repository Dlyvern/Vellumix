#include "tools/base64.hpp"

#include <algorithm>
#include <string_view>

namespace vlx::editor::tools
{
    std::string encodeBase64(std::span<const uint8_t> bytes)
    {
        constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

        std::string result;
        result.reserve((bytes.size() + 2) / 3 * 4);

        for(size_t i = 0; i < bytes.size(); i += 3)
        {
            const size_t count = std::min<size_t>(bytes.size() - i, 3);

            uint32_t group = uint32_t(bytes[i]) << 16;

            if(count > 1)
                group |= uint32_t(bytes[i + 1]) << 8;

            if(count > 2)
                group |= bytes[i + 2];

            result += alphabet[(group >> 18) & 63];
            result += alphabet[(group >> 12) & 63];
            result += count > 1 ? alphabet[(group >> 6) & 63] : '=';
            result += count > 2 ? alphabet[group & 63] : '=';
        }

        return result;
    }
} //namespace vlx::editor::tools

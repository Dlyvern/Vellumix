#ifndef VLX_EDITOR_TOOLS_BASE64_HPP
#define VLX_EDITOR_TOOLS_BASE64_HPP

#include <cstdint>
#include <span>
#include <string>

namespace vlx::editor::tools
{
    std::string encodeBase64(std::span<const uint8_t> bytes);
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_BASE64_HPP

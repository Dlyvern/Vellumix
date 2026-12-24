#ifndef VLX_REMOTE_PROTOCOL_HPP
#define VLX_REMOTE_PROTOCOL_HPP

#include <cstdint>
#include <string_view>

namespace vlx::remote
{
    inline constexpr uint16_t k_defaultPort = 47110;

    inline constexpr std::string_view k_listTools = "tools/list";
    inline constexpr std::string_view k_callTool = "tools/call";
} //namespace vlx::remote

#endif //VLX_REMOTE_PROTOCOL_HPP

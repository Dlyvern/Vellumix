#ifndef VLX_NET_IP_ADDRESS_HPP
#define VLX_NET_IP_ADDRESS_HPP

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace vlx::net
{
    struct IpAddress
    {
        std::array<uint8_t, 4> bytes{127, 0, 0, 1};

        static IpAddress localhost();
        static std::optional<IpAddress> parse(std::string_view text);

        std::string toString() const;

        bool operator==(const IpAddress&) const = default;
    };
} //namespace vlx::net

#endif //VLX_NET_IP_ADDRESS_HPP

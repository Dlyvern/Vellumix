#include "vellumix/net/ip_address.hpp"

#include <charconv>
#include <format>
#include <system_error>

namespace vlx::net
{
    IpAddress IpAddress::localhost()
    {
        return {};
    }

    std::optional<IpAddress> IpAddress::parse(std::string_view text)
    {
        IpAddress address;

        const char* current = text.data();
        const char* end = text.data() + text.size();

        for(size_t i = 0; i < address.bytes.size(); ++i)
        {
            if(i > 0)
            {
                if(current == end || *current != '.')
                    return std::nullopt;

                ++current;
            }

            const auto [next, error] = std::from_chars(current, end, address.bytes[i]);

            if(error != std::errc{})
                return std::nullopt;

            current = next;
        }

        if(current != end)
            return std::nullopt;

        return address;
    }

    std::string IpAddress::toString() const
    {
        return std::format("{}.{}.{}.{}", bytes[0], bytes[1], bytes[2], bytes[3]);
    }
} //namespace vlx::net

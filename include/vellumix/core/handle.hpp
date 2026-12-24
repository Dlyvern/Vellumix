#ifndef VLX_CORE_HANDLE_HPP
#define VLX_CORE_HANDLE_HPP

#include <cstdint>

namespace vlx::core
{
    template <typename Tag>
    struct Handle
    {
        uint32_t index{0};
        uint32_t generation{0};

        bool valid() const { return generation != 0; }

        bool operator==(const Handle&) const = default;
    };
}

#endif //VLX_CORE_HANDLE_HPP
#ifndef VLX_ENGINE_FOG_SETTINGS_HPP
#define VLX_ENGINE_FOG_SETTINGS_HPP

#include <cstdint>

namespace vlx::engine
{
    enum class FogQuality : uint32_t
    {
        Low,
        Medium,
        High
    };

    struct FogSettings
    {
        FogQuality quality{FogQuality::High};

        bool operator==(const FogSettings&) const = default;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_FOG_SETTINGS_HPP

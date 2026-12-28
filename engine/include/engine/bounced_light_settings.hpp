#ifndef VLX_ENGINE_BOUNCED_LIGHT_SETTINGS_HPP
#define VLX_ENGINE_BOUNCED_LIGHT_SETTINGS_HPP

#include <cstdint>

namespace vlx::engine
{
    enum class BouncedLightQuality : uint32_t
    {
        Low,
        Medium,
        High
    };

    struct BouncedLightSettings
    {
        bool enabled{false};
        BouncedLightQuality quality{BouncedLightQuality::High};

        bool operator==(const BouncedLightSettings&) const = default;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_BOUNCED_LIGHT_SETTINGS_HPP

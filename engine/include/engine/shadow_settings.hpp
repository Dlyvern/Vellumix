#ifndef VLX_ENGINE_SHADOW_SETTINGS_HPP
#define VLX_ENGINE_SHADOW_SETTINGS_HPP

#include "engine/detail_level.hpp"

#include <cstdint>

namespace vlx::engine
{
    enum class SoftSunQuality : uint32_t
    {
        Low,
        Medium,
        High
    };

    enum class WindShadowQuality : uint32_t
    {
        Low,
        Medium,
        High
    };

    struct ShadowSettings
    {
        bool enabled{true};
        uint32_t resolution{2048};
        DetailLevel detail{DetailLevel::Normal};
        float distance{100.0f};
        float splitLambda{0.75f};
        float normalBias{1.0f};
        float filterRadius{1.0f};
        bool softSun{false};
        SoftSunQuality softSunQuality{SoftSunQuality::High};
        bool localLights{true};
        uint32_t localResolution{512};
        WindShadowQuality windQuality{WindShadowQuality::High};

        bool operator==(const ShadowSettings&) const = default;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SHADOW_SETTINGS_HPP

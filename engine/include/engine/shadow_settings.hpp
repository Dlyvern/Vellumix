#ifndef VLX_ENGINE_SHADOW_SETTINGS_HPP
#define VLX_ENGINE_SHADOW_SETTINGS_HPP

#include "engine/detail_level.hpp"

#include <cstdint>

namespace vlx::engine
{
    struct ShadowSettings
    {
        bool enabled{true};
        uint32_t resolution{2048};
        DetailLevel detail{DetailLevel::Normal};
        float distance{100.0f};
        float splitLambda{0.75f};
        float normalBias{1.0f};
        float filterRadius{1.0f};
        bool localLights{true};
        uint32_t localResolution{512};

        bool operator==(const ShadowSettings&) const = default;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SHADOW_SETTINGS_HPP

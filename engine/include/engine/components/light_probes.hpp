#ifndef VLX_ENGINE_COMPONENTS_LIGHT_PROBES_HPP
#define VLX_ENGINE_COMPONENTS_LIGHT_PROBES_HPP

#include <cstdint>

namespace vlx::engine::components
{
    struct LightProbes
    {
        float spacing{1.0f};
        uint32_t detail{16};
        float bounceStrength{1.0f};
        float glowStrength{1.0f};
        float leakProtection{1.0f};
        float reactionSpeed{4.0f};

        bool operator==(const LightProbes&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_LIGHT_PROBES_HPP

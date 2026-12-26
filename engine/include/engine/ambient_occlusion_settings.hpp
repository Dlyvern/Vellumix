#ifndef VLX_ENGINE_AMBIENT_OCCLUSION_SETTINGS_HPP
#define VLX_ENGINE_AMBIENT_OCCLUSION_SETTINGS_HPP

#include <cstdint>

namespace vlx::engine
{
    enum class AmbientOcclusionQuality : uint32_t
    {
        Low,
        Medium,
        High
    };

    struct AmbientOcclusionSettings
    {
        static constexpr float k_maxStrength = 4.0f;
        static constexpr float k_minRadius = 0.1f;
        static constexpr float k_maxRadius = 5.0f;

        bool enabled{true};
        float strength{1.0f};
        float radius{1.0f};
        AmbientOcclusionQuality quality{AmbientOcclusionQuality::High};

        bool operator==(const AmbientOcclusionSettings&) const = default;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_AMBIENT_OCCLUSION_SETTINGS_HPP

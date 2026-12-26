#ifndef VLX_ENGINE_REFLECTION_SETTINGS_HPP
#define VLX_ENGINE_REFLECTION_SETTINGS_HPP

#include <cstdint>

namespace vlx::engine
{
    enum class ReflectionQuality : uint32_t
    {
        Low,
        Medium,
        High
    };

    struct ReflectionSettings
    {
        static constexpr float k_minRoughnessLimit = 0.1f;
        static constexpr float k_maxRoughnessLimit = 1.0f;

        bool enabled{false};
        ReflectionQuality quality{ReflectionQuality::High};
        float roughnessLimit{0.6f};

        bool operator==(const ReflectionSettings&) const = default;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_REFLECTION_SETTINGS_HPP

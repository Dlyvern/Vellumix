#ifndef VLX_ENGINE_CONTACT_SHADOW_SETTINGS_HPP
#define VLX_ENGINE_CONTACT_SHADOW_SETTINGS_HPP

#include <cstdint>

namespace vlx::engine
{
    enum class ContactShadowQuality : uint32_t
    {
        Low,
        Medium,
        High
    };

    struct ContactShadowSettings
    {
        static constexpr float k_minLength = 0.05f;
        static constexpr float k_maxLength = 2.0f;

        bool enabled{false};
        ContactShadowQuality quality{ContactShadowQuality::High};
        float length{0.3f};

        bool operator==(const ContactShadowSettings&) const = default;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_CONTACT_SHADOW_SETTINGS_HPP

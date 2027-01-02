#ifndef VLX_ENGINE_COMPONENTS_LIFE_SPAN_HPP
#define VLX_ENGINE_COMPONENTS_LIFE_SPAN_HPP

#include <algorithm>

namespace vlx::engine::components
{
    struct LifeSpan
    {
        float seconds{10.0f};
        float fadeIn{0.0f};
        float fadeOut{1.0f};
        float age{0.0f};

        bool isOver() const { return seconds > 0.0f && age >= seconds; }

        float getStrength() const
        {
            if(age <= 0.0f)
                return 1.0f;

            const float in = fadeIn > 0.0f ? age / fadeIn : 1.0f;
            const float out = fadeOut > 0.0f && seconds > 0.0f ? (seconds - age) / fadeOut : 1.0f;
            return std::clamp(std::min(in, out), 0.0f, 1.0f);
        }

        bool operator==(const LifeSpan&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_LIFE_SPAN_HPP

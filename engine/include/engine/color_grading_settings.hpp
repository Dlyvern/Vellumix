#ifndef VLX_ENGINE_COLOR_GRADING_SETTINGS_HPP
#define VLX_ENGINE_COLOR_GRADING_SETTINGS_HPP

#include "vellumix/math/math.hpp"

namespace vlx::engine
{
    struct ColorGradingSettings
    {
        static constexpr float k_neutralTemperature = 6500.0f;
        static constexpr float k_lowestTemperature = 1500.0f;
        static constexpr float k_highestTemperature = 15000.0f;

        struct Tones
        {
            math::Vec3 color{1.0f};
            float brightness{1.0f};
            float saturation{1.0f};

            bool operator==(const Tones&) const = default;
        };

        float temperature{k_neutralTemperature};
        float tint{0.0f};
        float contrast{1.0f};
        float saturation{1.0f};
        Tones shadows;
        Tones midtones;
        Tones highlights;

        bool operator==(const ColorGradingSettings&) const = default;
        bool changesPicture() const { return *this != ColorGradingSettings{}; }
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_COLOR_GRADING_SETTINGS_HPP

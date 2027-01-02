#ifndef VLX_ENGINE_COLOR_GRADING_HPP
#define VLX_ENGINE_COLOR_GRADING_HPP

#include "engine/color_grading_settings.hpp"

#include "vellumix/math/math.hpp"

#include <cstddef>

namespace vlx::engine
{
    struct ColorGrading
    {
        struct Tones
        {
            math::Vec3 color{1.0f};
            float saturation{1.0f};
        };

        math::Vec3 red{1.0f, 0.0f, 0.0f};
        float contrast{1.0f};
        math::Vec3 green{0.0f, 1.0f, 0.0f};
        float saturation{1.0f};
        math::Vec3 blue{0.0f, 0.0f, 1.0f};
        float padding{0.0f};
        Tones shadows;
        Tones midtones;
        Tones highlights;

        static ColorGrading make(const ColorGradingSettings& settings);

        math::Vec3 balance(const math::Vec3& color) const;
    };

    static_assert(offsetof(ColorGrading, shadows) == 48 && offsetof(ColorGrading, midtones) == 64 && offsetof(ColorGrading, highlights) == 80 && sizeof(ColorGrading) == 96, "ColorGrading must match the buffer in color_grading.glsl");
} //namespace vlx::engine

#endif //VLX_ENGINE_COLOR_GRADING_HPP

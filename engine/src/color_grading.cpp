#include "color_grading.hpp"

#include <algorithm>

namespace vlx::engine
{
    static float findBrightness(const math::Vec3& color)
    {
        return math::dot(color, {0.2126f, 0.7152f, 0.0722f});
    }

    static math::Vec2 findLampColor(float temperature)
    {
        const float squared = temperature * temperature;

        return
        {
            (0.860117757f + 1.54118254e-4f * temperature + 1.28641212e-7f * squared) / (1.0f + 8.42420235e-4f * temperature + 7.08145163e-7f * squared),
            (0.317398726f + 4.22806245e-5f * temperature + 4.20481691e-8f * squared) / (1.0f - 2.89741816e-5f * temperature + 1.61456053e-7f * squared)
        };
    }

    static math::Vec3 findWhite(float temperature, float tint)
    {
        constexpr float k_strongestTint = 0.05f;

        math::Vec2 place = findLampColor(temperature);

        const math::Vec2 colder = findLampColor(temperature * 1.01f) - place;
        place += math::Vec2(colder.y, -colder.x) / glm::length(colder) * tint * k_strongestTint;

        const float scale = 1.0f / (2.0f * place.x - 8.0f * place.y + 4.0f);
        const float x = 3.0f * place.x * scale;
        const float y = 2.0f * place.y * scale;

        return {x / y, 1.0f, (1.0f - x - y) / y};
    }

    static math::Mat3 findWhiteBalance(float temperature, float tint)
    {
        const math::Mat3 rgbToXyz
        {
            0.4124564f, 0.2126729f, 0.0193339f,
            0.3575761f, 0.7151522f, 0.1191920f,
            0.1804375f, 0.0721750f, 0.9503041f
        };

        const math::Mat3 xyzToEye
        {
            0.8951f, -0.7502f, 0.0389f,
            0.2664f, 1.7135f, -0.0685f,
            -0.1614f, 0.0367f, 1.0296f
        };

        const math::Vec3 wanted = xyzToEye * findWhite(ColorGradingSettings::k_neutralTemperature, 0.0f);
        const math::Vec3 change = wanted / (xyzToEye * findWhite(temperature, tint));

        math::Mat3 scale(1.0f);
        scale[0][0] = change.x;
        scale[1][1] = change.y;
        scale[2][2] = change.z;

        const math::Mat3 rgbToEye = xyzToEye * rgbToXyz;
        const math::Mat3 balance = math::inverse(rgbToEye) * scale * rgbToEye;

        return balance / findBrightness(balance * math::Vec3(1.0f));
    }

    static ColorGrading::Tones makeTones(const ColorGradingSettings::Tones& settings)
    {
        const math::Vec3 color = math::max(settings.color, math::Vec3(0.0f));
        const float brightness = findBrightness(color);
        const math::Vec3 tint = brightness > 0.0f ? color / brightness : math::Vec3(1.0f);

        return {tint * std::max(settings.brightness, 0.0f), std::max(settings.saturation, 0.0f)};
    }

    ColorGrading ColorGrading::make(const ColorGradingSettings& settings)
    {
        ColorGrading grading;

        if(!settings.changesPicture())
            return grading;

        const float temperature = std::clamp(settings.temperature, ColorGradingSettings::k_lowestTemperature, ColorGradingSettings::k_highestTemperature);
        const math::Mat3 columns = findWhiteBalance(temperature, std::clamp(settings.tint, -1.0f, 1.0f));

        grading.red = {columns[0].x, columns[1].x, columns[2].x};
        grading.green = {columns[0].y, columns[1].y, columns[2].y};
        grading.blue = {columns[0].z, columns[1].z, columns[2].z};
        grading.contrast = std::max(settings.contrast, 0.0f);
        grading.saturation = std::max(settings.saturation, 0.0f);
        grading.shadows = makeTones(settings.shadows);
        grading.midtones = makeTones(settings.midtones);
        grading.highlights = makeTones(settings.highlights);
        return grading;
    }

    math::Vec3 ColorGrading::balance(const math::Vec3& color) const
    {
        return {math::dot(red, color), math::dot(green, color), math::dot(blue, color)};
    }
} //namespace vlx::engine

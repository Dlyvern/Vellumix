#include "color_grading.hpp"

#include <doctest/doctest.h>

namespace vlx::tests
{
    using engine::ColorGrading;
    using engine::ColorGradingSettings;

    static float brightnessOf(const math::Vec3& color)
    {
        return math::dot(color, {0.2126f, 0.7152f, 0.0722f});
    }

    TEST_CASE("Color grading: the default sliders do not touch the picture")
    {
        const ColorGrading grading = ColorGrading::make({});
        const math::Vec3 color(0.3f, 2.0f, 0.05f);

        CHECK_FALSE(ColorGradingSettings{}.changesPicture());
        CHECK(grading.balance(color) == color);

        for(const ColorGrading::Tones& tones : {grading.shadows, grading.midtones, grading.highlights})
        {
            CHECK(tones.color == math::Vec3(1.0f));
            CHECK(tones.saturation == 1.0f);
        }
    }

    TEST_CASE("Color grading: a color for shadows, midtones or highlights colors a grey without changing its brightness")
    {
        ColorGradingSettings settings;
        settings.shadows.color = {0.1f, 0.2f, 0.6f};
        settings.midtones.color = {0.02f, 0.04f, 0.12f};
        settings.highlights.color = math::Vec3(0.0f);
        settings.highlights.brightness = 1.5f;
        settings.highlights.saturation = 0.25f;

        const ColorGrading grading = ColorGrading::make(settings);

        CHECK(settings.changesPicture());
        CHECK(grading.shadows.color.b > grading.shadows.color.g);
        CHECK(grading.shadows.color.g > grading.shadows.color.r);
        CHECK(brightnessOf(grading.shadows.color) == doctest::Approx(1.0f).epsilon(0.001));
        CHECK(math::length(grading.midtones.color - grading.shadows.color) < 0.001f);
        CHECK(grading.highlights.color == math::Vec3(1.5f));
        CHECK(grading.highlights.saturation == 0.25f);
    }

    TEST_CASE("Color grading: contrast and saturation alone leave the white balance as it is")
    {
        ColorGradingSettings settings;
        settings.contrast = 1.2f;
        settings.saturation = 0.5f;

        const ColorGrading grading = ColorGrading::make(settings);
        const math::Vec3 color(0.3f, 2.0f, 0.05f);
        const math::Vec3 balanced = grading.balance(color);

        CHECK(settings.changesPicture());
        CHECK(grading.contrast == 1.2f);
        CHECK(grading.saturation == 0.5f);
        CHECK(balanced.r == doctest::Approx(color.r).epsilon(0.001));
        CHECK(balanced.g == doctest::Approx(color.g).epsilon(0.001));
        CHECK(balanced.b == doctest::Approx(color.b).epsilon(0.001));
    }

    TEST_CASE("Color grading: a higher temperature is warmer, a lower one colder, and grey keeps its brightness")
    {
        const math::Vec3 grey(0.18f);

        for(const float temperature : {2000.0f, 3000.0f, 5000.0f, 8000.0f, 15000.0f})
        {
            CAPTURE(temperature);

            const math::Vec3 color = ColorGrading::make({.temperature = temperature}).balance(grey);

            CHECK((color.r > color.b) == (temperature > ColorGradingSettings::k_neutralTemperature));
            CHECK(brightnessOf(color) == doctest::Approx(0.18f).epsilon(0.001));
        }

        const math::Vec3 warm = ColorGrading::make({.temperature = 8000.0f}).balance(grey);
        const math::Vec3 warmer = ColorGrading::make({.temperature = 12000.0f}).balance(grey);

        CHECK(warmer.r - warmer.b > warm.r - warm.b);
    }

    TEST_CASE("Color grading: a positive tint is pink, a negative one green, and grey keeps its brightness")
    {
        const math::Vec3 grey(0.18f);
        const math::Vec3 pink = ColorGrading::make({.tint = 0.5f}).balance(grey);
        const math::Vec3 green = ColorGrading::make({.tint = -0.5f}).balance(grey);

        CHECK(pink.g < pink.r);
        CHECK(pink.g < pink.b);
        CHECK(green.g > green.r);
        CHECK(green.g > green.b);
        CHECK(brightnessOf(pink) == doctest::Approx(0.18f).epsilon(0.001));
        CHECK(brightnessOf(green) == doctest::Approx(0.18f).epsilon(0.001));
    }
} //namespace vlx::tests

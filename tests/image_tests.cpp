#include "image.hpp"

#include <doctest/doctest.h>

#include <cstdint>
#include <vector>

namespace vlx::tests
{
    static editor::Image makeNumberedImage(uint32_t width, uint32_t height)
    {
        editor::Image image{width, height, {}};

        for(uint32_t y = 0; y < height; ++y)
        {
            for(uint32_t x = 0; x < width; ++x)
                image.rgb.insert(image.rgb.end(), {static_cast<uint8_t>(x), static_cast<uint8_t>(y), 7});
        }

        return image;
    }

    TEST_CASE("Images: a part is cut out at the right place")
    {
        const editor::Image part = editor::cutOut(makeNumberedImage(5, 4), {3, 1, 2, 2});

        CHECK(part.width == 2);
        CHECK(part.height == 2);
        CHECK(part.rgb == std::vector<uint8_t>{3, 1, 7, 4, 1, 7, 3, 2, 7, 4, 2, 7});
    }

    TEST_CASE("Images: a part that reaches over the edge ends there")
    {
        const editor::Image image = makeNumberedImage(5, 4);

        const editor::Image corner = editor::cutOut(image, {4, 3, 10, 10});
        CHECK(corner.width == 1);
        CHECK(corner.height == 1);
        CHECK(corner.rgb == std::vector<uint8_t>{4, 3, 7});

        const editor::Image outside = editor::cutOut(image, {9, 9, 3, 3});
        CHECK(outside.width == 0);
        CHECK(outside.height == 0);
        CHECK(outside.rgb.empty());
    }
} //namespace vlx::tests

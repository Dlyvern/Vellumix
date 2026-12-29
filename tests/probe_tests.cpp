#include "probe_faces.hpp"
#include "probe_placement.hpp"

#include "vellumix/math/math.hpp"

#include "glm/gtc/packing.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace vlx::tests
{
    struct Wall
    {
        int axis{0};
        float distance{0.0f};
        bool showsBackSide{false};
    };

    std::vector<uint32_t> photograph(const std::vector<Wall>& walls, uint32_t detail)
    {
        const uint32_t width = engine::k_probeFacesX * detail;
        const uint32_t texels = width * engine::k_probeFacesY * detail;
        std::vector<uint32_t> words(texels * 2, 0);

        for(uint32_t texel = 0; texel < texels; ++texel)
        {
            const uint32_t x = texel % width;
            const uint32_t y = texel / width;
            const engine::ProbeFace& face = engine::k_probeFaces[(y / detail) * engine::k_probeFacesX + x / detail];
            const float left = (static_cast<float>(x % detail) + 0.5f) / static_cast<float>(detail) * 2.0f - 1.0f;
            const float down = (static_cast<float>(y % detail) + 0.5f) / static_cast<float>(detail) * 2.0f - 1.0f;
            const math::Vec3 direction = math::normalize(face.forward + math::cross(face.forward, face.up) * left - face.up * down);

            float reach = 60000.0f;
            float sign = 1.0f;

            for(const Wall& wall : walls)
            {
                const float hit = wall.distance / direction[wall.axis];

                if(hit <= 0.0f || hit >= reach)
                    continue;

                reach = hit;
                sign = wall.showsBackSide ? -1.0f : 1.0f;
            }

            words[texels + (texels + texel) / 2] |= static_cast<uint32_t>(glm::packHalf1x16(reach * sign)) << (texel % 2 * 16);
        }

        return words;
    }

    std::optional<math::Vec3> place(const std::vector<Wall>& walls, const math::Vec3& offset = math::Vec3(0.0f))
    {
        constexpr uint32_t k_detail = 16;

        engine::ProbePlacement placement;
        return placement.findBetterOffset(photograph(walls, k_detail), k_detail, offset, 1.0f);
    }

    TEST_CASE("Light probes: a probe in open air stays where it is")
    {
        CHECK_FALSE(place({}).has_value());
        CHECK_FALSE(place({{1, -0.4f}}).has_value());
    }

    TEST_CASE("Light probes: a probe just above the floor moves up")
    {
        const std::optional<math::Vec3> offset = place({{1, -0.05f}});

        REQUIRE(offset.has_value());
        CHECK(offset->y > 0.2f);
        CHECK(offset->y < 0.26f);
        CHECK(std::abs(offset->x) < 0.05f);
        CHECK(std::abs(offset->z) < 0.05f);
    }

    TEST_CASE("Light probes: a probe between two walls goes to the middle and never through a wall")
    {
        const std::optional<math::Vec3> offset = place({{0, 0.02f}, {0, -0.3f}});

        REQUIRE(offset.has_value());
        CHECK(offset->x > -0.18f);
        CHECK(offset->x < -0.1f);
    }

    TEST_CASE("Light probes: a probe behind a wall moves through it")
    {
        const std::optional<math::Vec3> offset = place({{1, 0.2f, true}});

        REQUIRE(offset.has_value());
        CHECK(offset->y > 0.3f);
        CHECK(offset->y <= 0.45f);
    }

    TEST_CASE("Light probes: a probe never leaves its own cell")
    {
        CHECK_FALSE(place({{1, 0.44f, true}}).has_value());

        const std::optional<math::Vec3> offset = place({{1, -0.05f}}, {0.0f, 0.35f, 0.0f});

        REQUIRE(offset.has_value());
        CHECK(offset->y <= 0.4501f);
    }
} //namespace vlx::tests

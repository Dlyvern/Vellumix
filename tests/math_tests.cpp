#include "vellumix/math/aabb.hpp"
#include "vellumix/math/frustum.hpp"
#include "vellumix/math/math.hpp"

#include <doctest/doctest.h>

namespace vlx::tests
{
    TEST_CASE("Math: boxes in view are visible, boxes behind, beside and too far away are not")
    {
        const math::Vec3 eye(5.0f, 2.0f, 1.0f);
        const math::Mat4 view = math::lookAt(eye, eye + math::Vec3(0.0f, 0.0f, -1.0f), {0.0f, 1.0f, 0.0f});
        const math::Mat4 projection = math::perspective(math::radians(60.0f), 16.0f / 9.0f, 0.1f, 100.0f);
        const math::Frustum frustum = math::makeFrustum(projection * view);

        const auto isVisible = [&](const math::Vec3& fromEye)
        {
            const math::Vec3 center = eye + fromEye;
            return math::intersects(frustum, math::AABB{center - math::Vec3(0.5f), center + math::Vec3(0.5f)});
        };

        CHECK(isVisible({0.0f, 0.0f, -10.0f}));
        CHECK(isVisible({0.0f, 0.0f, -99.0f}));
        CHECK(isVisible({0.0f, 5.9f, -10.0f}));
        CHECK(isVisible({0.0f, -5.9f, -10.0f}));
        CHECK(isVisible({10.4f, 0.0f, -10.0f}));
        CHECK(isVisible({-10.4f, 0.0f, -10.0f}));

        CHECK_FALSE(isVisible({0.0f, 0.0f, 10.0f}));
        CHECK_FALSE(isVisible({0.0f, 0.0f, -110.0f}));
        CHECK_FALSE(isVisible({0.0f, 7.5f, -10.0f}));
        CHECK_FALSE(isVisible({0.0f, -7.5f, -10.0f}));
        CHECK_FALSE(isVisible({12.5f, 0.0f, -10.0f}));
        CHECK_FALSE(isVisible({-12.5f, 0.0f, -10.0f}));
    }
} //namespace vlx::tests

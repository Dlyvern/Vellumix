#include "decal_placement.hpp"
#include "surface_depths.hpp"

#include "engine/camera.hpp"
#include "engine/components/decal.hpp"
#include "engine/components/transform.hpp"

#include "vellumix/math/math.hpp"

#include <doctest/doctest.h>

#include <functional>
#include <optional>

namespace vlx::tests
{
    using editor::DecalPlacement;
    using editor::SurfaceDepths;
    using editor::SurfacePoint;
    using engine::components::Decal;
    using engine::components::Transform;

    struct Plane
    {
        math::Vec3 point{0.0f};
        math::Vec3 normal{0.0f, 1.0f, 0.0f};
    };

    using FindPlane = std::function<std::optional<Plane>(math::Vec2 pixel)>;

    static constexpr math::Vec2 k_pictureSize(1920.0f, 1080.0f);

    static engine::Camera makeCamera(const math::Vec3& position, float yaw, float pitch)
    {
        engine::Camera camera;
        camera.setAspect(k_pictureSize.x / k_pictureSize.y);
        camera.setPosition(position);
        camera.setYaw(yaw);
        camera.setPitch(pitch);
        return camera;
    }

    static SurfaceDepths::View makeView(const engine::Camera& camera, math::Vec2 pixel)
    {
        const math::Mat4 rotation = math::Mat4(math::Mat3(camera.getViewMatrix()));
        return {math::inverse(camera.getProjectionMatrix() * rotation), camera.getPosition(), k_pictureSize, pixel};
    }

    static float findDepth(const engine::Camera& camera, math::Vec2 pixel, const std::optional<Plane>& plane)
    {
        if(!plane)
            return SurfaceDepths::k_nothing;

        const math::Mat4 worldToClip = camera.getProjectionMatrix() * camera.getViewMatrix();
        const math::Vec4 target = math::inverse(worldToClip) * math::Vec4((pixel + 0.5f) / k_pictureSize * 2.0f - 1.0f, 0.5f, 1.0f);
        const math::Vec3 way = math::normalize(math::Vec3(target) / target.w - camera.getPosition());
        const float distance = math::dot(plane->point - camera.getPosition(), plane->normal) / math::dot(way, plane->normal);
        const math::Vec4 clip = worldToClip * math::Vec4(camera.getPosition() + way * distance, 1.0f);
        return clip.z / clip.w;
    }

    static std::optional<SurfacePoint> findSurface(const engine::Camera& camera, math::Vec2 pixel, const FindPlane& findPlane)
    {
        SurfaceDepths depths;

        for(int i = 0; i < SurfaceDepths::k_perLine; ++i)
        {
            const float offset = static_cast<float>((i - SurfaceDepths::k_perLine / 2) * SurfaceDepths::k_spacing);
            const math::Vec2 across = pixel + math::Vec2(offset, 0.0f);
            const math::Vec2 down = pixel + math::Vec2(0.0f, offset);
            depths.across[i] = findDepth(camera, across, findPlane(across));
            depths.down[i] = findDepth(camera, down, findPlane(down));
        }

        return depths.findSurface(makeView(camera, pixel));
    }

    static void checkSame(const math::Vec3& a, const math::Vec3& b, float tolerance)
    {
        INFO("(", a.x, ", ", a.y, ", ", a.z, ") and (", b.x, ", ", b.y, ", ", b.z, ")");
        CHECK(math::length(a - b) < tolerance);
    }

    static math::Vec3 turn(const Transform& transform, const math::Vec3& direction)
    {
        return math::Vec3(transform.matrix() * math::Vec4(direction, 0.0f));
    }

    TEST_CASE("The surface under the mouse is found from the depth picture")
    {
        const engine::Camera camera = makeCamera({100.0f, 2.0f, -50.0f}, -60.0f, -20.0f);
        const Plane floor{{0.0f, 0.5f, 0.0f}, {0.0f, 1.0f, 0.0f}};
        const Plane wall{{100.0f, 0.0f, -60.0f}, math::normalize(math::Vec3(0.3f, 0.0f, 1.0f))};

        for(const Plane& plane : {floor, wall})
        {
            const std::optional<SurfacePoint> surface = findSurface(camera, {900.0f, 700.0f}, [&](math::Vec2) { return plane; });

            REQUIRE(surface);
            CHECK(math::dot(surface->position - plane.point, plane.normal) == doctest::Approx(0.0f).epsilon(0.01));
            checkSame(surface->normal, plane.normal, 0.01f);
        }
    }

    TEST_CASE("The surface under the mouse keeps its direction right beside an edge")
    {
        const engine::Camera camera = makeCamera({0.0f, 2.0f, 0.0f}, -90.0f, 0.0f);
        const Plane nearWall{{0.0f, 0.0f, -3.0f}, {0.0f, 0.0f, 1.0f}};
        const Plane farWall{{0.0f, 0.0f, -40.0f}, {0.0f, 0.0f, 1.0f}};
        const math::Vec2 pixel(960.0f, 540.0f);

        for(const float side : {-1.0f, 1.0f})
        {
            const auto findPlane = [&](math::Vec2 place) -> std::optional<Plane> { return (place.x - pixel.x) * side > 1.0f || (place.y - pixel.y) * side > 1.0f ? farWall : nearWall; };
            const std::optional<SurfacePoint> surface = findSurface(camera, pixel, findPlane);

            REQUIRE(surface);
            CHECK(surface->position.z == doctest::Approx(-3.0f).epsilon(0.001));
            checkSame(surface->normal, nearWall.normal, 0.01f);
        }
    }

    TEST_CASE("There is no surface under the mouse in the sky")
    {
        const engine::Camera camera = makeCamera({0.0f, 2.0f, 0.0f}, -90.0f, 30.0f);
        CHECK_FALSE(findSurface(camera, {960.0f, 540.0f}, [](math::Vec2) { return std::nullopt; }));
    }

    TEST_CASE("A decal on a wall points into the wall and stands upright")
    {
        for(const math::Vec3& normal : {math::Vec3(0.0f, 0.0f, 1.0f), math::Vec3(-1.0f, 0.0f, 0.0f), math::normalize(math::Vec3(0.6f, 0.0f, -0.8f)), math::normalize(math::Vec3(0.0f, 0.4f, 1.0f))})
        {
            const Transform decal = DecalPlacement::find({{1.0f, 2.0f, 3.0f}, normal}, {1.0f, 0.0f, 0.0f});

            checkSame(decal.position, {1.0f, 2.0f, 3.0f}, 0.0001f);
            checkSame(turn(decal, {0.0f, 0.0f, -1.0f}), -normal, 0.001f);
            CHECK(turn(decal, {1.0f, 0.0f, 0.0f}).y == doctest::Approx(0.0f));
            CHECK(turn(decal, {0.0f, 1.0f, 0.0f}).y > 0.9f);
        }
    }

    TEST_CASE("The top of a decal on the floor points away from the camera, on the ceiling towards it")
    {
        for(const float yaw : {-90.0f, 20.0f, 135.0f})
        {
            const engine::Camera camera = makeCamera({0.0f, 2.0f, 0.0f}, yaw, -30.0f);
            const math::Vec3 ahead = math::normalize(math::Vec3(camera.getForward().x, 0.0f, camera.getForward().z));
            const Transform onFloor = DecalPlacement::find({{}, {0.0f, 1.0f, 0.0f}}, camera.getRight());
            const Transform onCeiling = DecalPlacement::find({{}, {0.0f, -1.0f, 0.0f}}, camera.getRight());

            checkSame(turn(onFloor, {0.0f, 1.0f, 0.0f}), ahead, 0.001f);
            checkSame(turn(onFloor, {1.0f, 0.0f, 0.0f}), camera.getRight(), 0.001f);
            checkSame(turn(onFloor, {0.0f, 0.0f, -1.0f}), {0.0f, -1.0f, 0.0f}, 0.001f);
            checkSame(turn(onCeiling, {0.0f, 1.0f, 0.0f}), -ahead, 0.001f);
            checkSame(turn(onCeiling, {1.0f, 0.0f, 0.0f}), camera.getRight(), 0.001f);
            checkSame(turn(onCeiling, {0.0f, 0.0f, -1.0f}), {0.0f, 1.0f, 0.0f}, 0.001f);
        }
    }

    TEST_CASE("A decal on a nearly straight wall is turned exactly straight")
    {
        const Transform decal = DecalPlacement::find({{}, math::normalize(math::Vec3(0.004f, -0.003f, 1.0f))}, {1.0f, 0.0f, 0.0f});
        CHECK(decal.rotation == math::Quat(1.0f, 0.0f, 0.0f, 0.0f));
    }

    TEST_CASE("A new decal gets the shape of its picture")
    {
        const math::Vec3 usual = Decal{}.size;

        CHECK(DecalPlacement::findSize({1024.0f, 512.0f}) == math::Vec3(usual.x, usual.x * 0.5f, usual.z));
        CHECK(DecalPlacement::findSize({256.0f, 1024.0f}) == math::Vec3(usual.x, usual.x * 4.0f, usual.z));
        CHECK(DecalPlacement::findSize({0.0f, 0.0f}) == usual);
    }
} //namespace vlx::tests

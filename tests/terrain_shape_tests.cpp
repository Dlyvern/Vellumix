#include "terrain_shapes.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <limits>

namespace vlx::tests
{
    using engine::TerrainHeights;
    using engine::TerrainShapes;
    using engine::components::TerrainShape;

    class TestShapes
    {
    public:
        static constexpr float k_ground = 10.0f;

        void add(const TerrainShape& shape, const math::Mat4& world)
        {
            m_shapes.add(shape, shape.getPlace(world), k_size);
        }

        void add(const TerrainShape& shape, const math::Vec3& position)
        {
            add(shape, math::translate(math::identity(), position));
        }

        float getHeight(float x, float z) const
        {
            TerrainHeights heights(k_size);
            const auto row = static_cast<uint32_t>(z + k_size * 0.5f);
            const auto column = static_cast<uint32_t>(x + k_size * 0.5f);

            for(uint32_t i = 0; i < heights.getPointsPerSide(); ++i)
                heights.set(i, row, k_ground);

            m_shapes.changeRow(heights, row);
            return heights.get(column, row);
        }

        const TerrainShapes& get() const { return m_shapes; }

    private:
        static constexpr float k_size = 256.0f;

        TerrainShapes m_shapes;
    };

    static constexpr float k_ground = TestShapes::k_ground;

    TEST_CASE("Terrain shapes: a shape raises or lowers the ground inside its border and nothing outside")
    {
        for(const float height : {40.0f, -25.0f})
        {
            TestShapes shapes;
            shapes.add({.size = 100.0f, .height = height, .softEdge = 0.5f}, {20.0f, 7.0f, -30.0f});

            CHECK(shapes.getHeight(20.0f, -30.0f) == k_ground + height);
            CHECK(shapes.getHeight(44.0f, -30.0f) == k_ground + height);
            CHECK(shapes.getHeight(20.0f, 7.0f) < k_ground + std::max(height, 0.0f));
            CHECK(shapes.getHeight(20.0f, 20.0f) == k_ground);
            CHECK(shapes.getHeight(70.0f, -30.0f) == k_ground);
            CHECK(shapes.getHeight(56.0f, 6.0f) == k_ground);
            CHECK(shapes.getHeight(-128.0f, 128.0f) == k_ground);
        }
    }

    TEST_CASE("Terrain shapes: the soft edge goes from a wall to a slope up to the middle")
    {
        TestShapes wall;
        wall.add({.size = 100.0f, .height = 40.0f, .softEdge = 0.0f}, math::Vec3(0.0f));
        CHECK(wall.getHeight(49.0f, 0.0f) == k_ground + 40.0f);
        CHECK(wall.getHeight(50.0f, 0.0f) == k_ground);

        TestShapes slope;
        slope.add({.size = 100.0f, .height = 40.0f, .softEdge = 1.0f}, math::Vec3(0.0f));
        CHECK(slope.getHeight(0.0f, 0.0f) == k_ground + 40.0f);
        CHECK(slope.getHeight(25.0f, 0.0f) == doctest::Approx(k_ground + 20.0f));
        CHECK(slope.getHeight(10.0f, 0.0f) > slope.getHeight(25.0f, 0.0f));
        CHECK(slope.getHeight(25.0f, 0.0f) > slope.getHeight(45.0f, 0.0f));
    }

    TEST_CASE("Terrain shapes: flat shapes come after all others, and the smaller one wins")
    {
        const TerrainShape mountain{.size = 200.0f, .height = 80.0f};
        const TerrainShape camp{.size = 60.0f, .height = 3.0f, .softEdge = 0.2f, .mode = TerrainShape::Mode::Flat};
        const TerrainShape pond{.size = 20.0f, .height = -2.0f, .softEdge = 0.0f, .mode = TerrainShape::Mode::Flat};
        const math::Vec3 place(0.0f, 12.0f, 0.0f);

        TestShapes first;
        first.add(mountain, place);
        first.add(camp, place);
        first.add(pond, place);

        TestShapes second;
        second.add(pond, place);
        second.add(camp, place);
        second.add(mountain, place);

        CHECK(first.get() == second.get());

        for(const TestShapes& shapes : {first, second})
        {
            CHECK(shapes.getHeight(0.0f, 5.0f) == 10.0f);
            CHECK(shapes.getHeight(15.0f, 10.0f) == 15.0f);
            CHECK(shapes.getHeight(40.0f, 0.0f) > 15.0f + k_ground);
        }
    }

    TEST_CASE("Terrain shapes: a shape follows the scale and the turn of its entity")
    {
        const math::Mat4 place = math::translate(math::identity(), math::Vec3(10.0f, 0.0f, 0.0f));
        const math::Mat4 turned = math::rotate(place, math::radians(90.0f), math::Vec3(0.0f, 1.0f, 0.0f));

        TestShapes shapes;
        shapes.add({.size = 20.0f, .height = 5.0f, .softEdge = 0.0f}, math::scale(turned, math::Vec3(4.0f, 2.0f, 1.0f)));

        CHECK(shapes.getHeight(10.0f, 39.0f) == k_ground + 10.0f);
        CHECK(shapes.getHeight(10.0f, -39.0f) == k_ground + 10.0f);
        CHECK(shapes.getHeight(10.0f, 41.0f) == k_ground);
        CHECK(shapes.getHeight(19.0f, 0.0f) == k_ground + 10.0f);
        CHECK(shapes.getHeight(21.0f, 0.0f) == k_ground);
    }

    TEST_CASE("Terrain shapes: shapes that can not change the ground are left out")
    {
        constexpr float k_nothing = std::numeric_limits<float>::quiet_NaN();
        constexpr float k_endless = std::numeric_limits<float>::infinity();
        const math::Mat4 tipped = math::rotate(math::identity(), math::radians(90.0f), math::Vec3(1.0f, 0.0f, 0.0f));

        TestShapes shapes;
        shapes.add({.size = 100.0f}, {179.0f, 0.0f, 0.0f});
        shapes.add({.size = 100.0f}, {0.0f, 0.0f, -179.0f});
        shapes.add({.height = 0.0f}, math::Vec3(0.0f));
        shapes.add({.size = k_nothing}, math::Vec3(0.0f));
        shapes.add({.height = k_nothing}, math::Vec3(0.0f));
        shapes.add({.softEdge = k_nothing}, math::Vec3(0.0f));
        shapes.add({}, {k_endless, 0.0f, 0.0f});
        shapes.add({}, math::scale(math::identity(), math::Vec3(0.0f)));
        shapes.add({}, tipped);
        CHECK(shapes.get().isEmpty());

        shapes.add({.size = 100.0f}, {177.0f, 0.0f, 0.0f});
        CHECK_FALSE(shapes.get().isEmpty());
    }
} //namespace vlx::tests

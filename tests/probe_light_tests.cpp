#include "probe_cache.hpp"
#include "probe_grid.hpp"
#include "probe_grids.hpp"
#include "probe_light.hpp"
#include "probe_tour.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include "glm/gtc/packing.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <unordered_set>
#include <vector>

namespace vlx::tests
{
    using engine::ProbeCache;
    using engine::ProbeCell;
    using engine::ProbeGrid;
    using engine::ProbeGrids;
    using engine::ProbeLight;
    using engine::ProbeLighting;
    using engine::ProbeTour;

    static ProbeLighting makeLighting()
    {
        ProbeLighting lighting;
        lighting.sunDirection = math::Vec3(0.0f, 1.0f, 0.0f);
        lighting.sunIlluminance = math::Vec3(100000.0f, 90000.0f, 80000.0f);
        lighting.skyBrightness = math::Vec3(1000.0f);
        return lighting;
    }

    static ProbeLight makeLight(float brightness)
    {
        ProbeLight light;
        light.lighting = makeLighting();
        light.words.fill(glm::packF3x9_E1x5(math::Vec3(brightness)));
        return light;
    }

    static math::Vec3 turnSun(float degrees)
    {
        return {std::sin(math::radians(degrees)), std::cos(math::radians(degrees)), 0.0f};
    }

    static ProbeCache makeFilledCache(const std::vector<ProbeCell>& cells, float spacing)
    {
        ProbeCache cache;
        cache.setLimit(std::numeric_limits<uint64_t>::max());

        for(const ProbeCell& cell : cells)
            cache.store(cell, math::Vec3(cell.cell) * spacing, 0.0, 0.0, std::vector<uint32_t>(4, 1));

        return cache;
    }

    TEST_CASE("Saved probe light: it is used again only under the same sun and sky")
    {
        const ProbeLighting saved = makeLighting();
        CHECK(saved.isSimilar(saved));

        ProbeLighting now = saved;
        now.sunDirection = turnSun(2.0f);
        CHECK(saved.isSimilar(now));
        now.sunDirection = turnSun(4.0f);
        CHECK_FALSE(saved.isSimilar(now));

        now = saved;
        now.sunIlluminance = saved.sunIlluminance * 1.05f;
        CHECK(saved.isSimilar(now));
        now.sunIlluminance = saved.sunIlluminance * 1.3f;
        CHECK_FALSE(saved.isSimilar(now));
        CHECK_FALSE(now.isSimilar(saved));

        now = saved;
        now.sunIlluminance = math::Vec3(0.0f);
        now.skyBrightness = math::Vec3(0.0f);
        CHECK_FALSE(saved.isSimilar(now));
        CHECK_FALSE(now.isSimilar(saved));

        now = saved;
        now.skyBrightness = math::Vec3(0.0f);
        CHECK_FALSE(saved.isSimilar(now));

        now = saved;
        now.sky.cloudCoverage = 0.9f;
        CHECK_FALSE(saved.isSimilar(now));

        now = saved;
        now.sky.windDirection = 200.0f;
        now.sky.windSpeed = 60.0f;
        CHECK(saved.isSimilar(now));

        now = saved;
        now.bounceStrength = 2.0f;
        CHECK_FALSE(saved.isSimilar(now));

        now = saved;
        now.glowStrength = 0.0f;
        CHECK_FALSE(saved.isSimilar(now));
    }

    TEST_CASE("Saved probe light: where the sun stands does not matter in a scene without sun and sky")
    {
        ProbeLighting dark = makeLighting();
        dark.sunIlluminance = math::Vec3(0.0f);
        dark.skyBrightness = math::Vec3(0.0f);

        ProbeLighting turned = dark;
        turned.sunDirection = turnSun(90.0f);
        CHECK(dark.isSimilar(turned));

        turned.skyBrightness = math::Vec3(10.0f);
        dark.skyBrightness = math::Vec3(10.0f);
        CHECK_FALSE(dark.isSimilar(turned));
    }

    TEST_CASE("Saved probe light: only a light that changed is stored again")
    {
        const ProbeCell cell{0, {1, 2, 3}};
        const math::Vec3 position(1.0f, 2.0f, 3.0f);
        ProbeCache cache = makeFilledCache({cell}, 1.0f);

        cache.storeLight(cell, position, makeLight(10.0f), 1.0, false);
        const std::shared_ptr<const ProbeLight> first = cache.find(cell)->light;
        REQUIRE(first.get());

        cache.storeLight(cell, position, makeLight(10.1f), 2.0, false);
        CHECK(cache.find(cell)->light.get() == first.get());

        cache.storeLight(cell, position, makeLight(12.0f), 3.0, false);
        CHECK(cache.find(cell)->light->words == makeLight(12.0f).words);

        ProbeLight evening = makeLight(12.0f);
        evening.lighting.sunDirection = turnSun(60.0f);
        cache.storeLight(cell, position, evening, 4.0, false);
        CHECK(cache.find(cell)->light->lighting.isSimilar(evening.lighting));
    }

    TEST_CASE("Saved probe light: it belongs to the photo of the same place")
    {
        const ProbeCell cell{0, {1, 2, 3}};
        const math::Vec3 position(1.0f, 2.0f, 3.0f);
        const math::Vec3 otherPosition(1.3f, 2.0f, 3.0f);
        const std::vector<uint32_t> words(4, 2);
        ProbeCache cache = makeFilledCache({cell}, 1.0f);

        cache.storeLight(cell, otherPosition, makeLight(10.0f), 0.0, true);
        cache.storeLight({0, {9, 9, 9}}, math::Vec3(9.0f), makeLight(10.0f), 0.0, false);
        CHECK_FALSE(cache.find(cell)->light.get());
        CHECK(cache.getCount() == 1);

        cache.storeLight(cell, position, makeLight(10.0f), 0.0, false);
        cache.store(cell, position, 1.0, 1.0, words);
        CHECK(cache.find(cell)->light.get());

        cache.store(cell, otherPosition, 2.0, 2.0, words);
        CHECK_FALSE(cache.find(cell)->light.get());
    }

    TEST_CASE("Saved probe light: a place with it is shown at once and rests while others are still coming")
    {
        constexpr double k_now = 10.0;

        ProbeGrids grids;
        std::vector<uint32_t> relights;

        grids.reset(math::IVec3(4), 1.0f, false);
        grids.follow(math::Vec3(0.0f), false);

        const std::optional<uint32_t> lit = grids.find({0, {0, 0, 0}});
        const std::optional<uint32_t> unlit = grids.find({0, {1, 0, 0}});
        REQUIRE(lit);
        REQUIRE(unlit);

        grids.markRestored(*lit, math::Vec3(0.0f), k_now);
        grids.markRestored(*unlit, math::Vec3(1.0f, 0.0f, 0.0f), k_now);
        grids.markLit(*lit, k_now);

        const ProbeGrid& grid = grids.getGrids().front();
        CHECK(grids.isReady(*lit));
        CHECK_FALSE(grids.isReady(*unlit));
        CHECK(grid.getFade(*lit, k_now) == 1.0f);
        CHECK(grid.getFade(*unlit, k_now) == 0.0f);

        grids.chooseRelights(64, k_now, true, relights);
        CHECK(relights == std::vector{*unlit});

        grids.chooseRelights(64, k_now, false, relights);
        CHECK(relights.size() == 2);

        CHECK_FALSE(grids.hasSettled(*lit, k_now + 60.0));
        grids.relight(*lit, k_now + 0.1, 1.0f);
        CHECK_FALSE(grids.hasSettled(*lit, k_now + 1.0));
        CHECK(grids.hasSettled(*lit, k_now + 60.0));
    }

    TEST_CASE("Saved probe light: places fade in while walking, not after a jump")
    {
        constexpr double k_now = 10.0;

        ProbeGrid grid;
        grid.reset(math::IVec3(8), 1.0f);
        grid.follow(math::Vec3(0.0f), false);

        const auto showNew = [&grid](const math::IVec3& cell)
        {
            const std::optional<uint32_t> slot = grid.findSlot(cell);
            REQUIRE(slot);
            grid.markRestored(*slot, math::Vec3(cell), k_now);
            grid.markLit(*slot, k_now);
            return grid.getFade(*slot, k_now);
        };

        CHECK(showNew({0, 0, 0}) == 1.0f);

        grid.follow(math::Vec3(1.0f, 0.0f, 0.0f), false);
        CHECK(showNew({4, 0, 0}) == 0.0f);

        grid.follow(math::Vec3(50.0f, 0.0f, 0.0f), false);
        CHECK(showNew({50, 0, 0}) == 1.0f);

        grid.follow(math::Vec3(51.0f, 0.0f, 0.0f), true);
        CHECK(showNew({54, 0, 0}) == 1.0f);
    }

    TEST_CASE("Probe grids: the wide grid covers a house from the ground to the roof, wherever the viewer came from")
    {
        const math::AABB house{math::Vec3(-50.0f, -0.6f, -50.0f), math::Vec3(50.0f, 23.0f, 50.0f)};
        const math::Vec3 street(-9.0f, 2.0f, 6.0f);

        ProbeGrids grids;
        grids.reset(math::IVec3(32, 8, 32), 1.0f, true);
        grids.setSceneBounds(house);

        const auto coversHouse = [&](const math::Vec3& viewer)
        {
            grids.follow(viewer, false);

            const ProbeGrid& wide = grids.getWidest();
            const float low = static_cast<float>(wide.getFirstCell().y) * wide.getSpacing();
            const float high = static_cast<float>(wide.getFirstCell().y + wide.getCount().y - 1) * wide.getSpacing();

            return low <= house.min.y && high >= house.max.y;
        };

        CHECK(coversHouse(street));

        for(const float height : {0.0f, 10.0f, 22.0f, 1.0f, 26.0f})
        {
            CHECK(coversHouse({street.x, height, street.z}));
            CHECK(coversHouse(street));
        }

        CHECK(grids.getGrids().front().getFirstCell() == math::IVec3(-25, -2, -10));
    }

    TEST_CASE("Probe grids: the wide grid stays around the viewer above, below and inside a scene that is higher than itself")
    {
        const math::AABB tower{math::Vec3(-50.0f, 0.0f, -50.0f), math::Vec3(50.0f, 200.0f, 50.0f)};

        ProbeGrids grids;
        grids.reset(math::IVec3(32, 8, 32), 1.0f, true);
        grids.setSceneBounds(tower);

        const auto findLow = [&grids](float height)
        {
            grids.follow({0.0f, height, 0.0f}, false);
            return static_cast<float>(grids.getWidest().getFirstCell().y) * grids.getWidest().getSpacing();
        };

        CHECK(findLow(2.0f) == 0.0f);
        CHECK(findLow(100.0f) == 84.0f);
        CHECK(findLow(198.0f) == 172.0f);
        CHECK(findLow(300.0f) == 272.0f);
        CHECK(findLow(-60.0f) == -60.0f);

        grids.setSceneBounds(std::nullopt);
        CHECK(findLow(2.0f) == -12.0f);
    }

    TEST_CASE("Light tour: every place lies inside the grid of one stop, the first stop is next to the viewer")
    {
        const std::vector<ProbeTour::Area> areas{{math::IVec3(12, 6, 12), 1.5f}, {math::IVec3(12, 6, 12), 6.0f}};
        const math::Vec3 viewer(40.3f, 5.1f, -7.8f);

        std::vector<ProbeCell> cells;

        for(int32_t x = -30; x <= 60; x += 3)
        {
            for(int32_t z = -20; z <= 20; ++z)
            {
                cells.push_back({0, {x, z % 7, z}});
                cells.push_back({1, {x / 4, z % 3, z / 4}});
            }
        }

        const std::unordered_set<ProbeCell, engine::ProbeCellHash> wanted(cells.begin(), cells.end());
        std::unordered_set<ProbeCell, engine::ProbeCellHash> visited;

        ProbeGrids grids;
        grids.reset(areas.front().count, areas.front().spacing, true);
        grids.setSceneBounds(math::AABB{math::Vec3(-100.0f), math::Vec3(100.0f, -40.0f, 100.0f)});

        ProbeTour tour;
        tour.start(cells, areas, viewer);
        CHECK(tour.isActive());
        CHECK(tour.getCellCount() == wanted.size());

        size_t stops = 0;
        size_t outside = 0;
        size_t twice = 0;

        while(tour.goOn())
        {
            if(stops++ == 0)
                CHECK(math::length(tour.getStop() - viewer) < 20.0f);

            REQUIRE(stops < 500);
            grids.goTo(tour.getStop());

            const std::vector<ProbeCell> taken = tour.takeCells();
            CHECK_FALSE(taken.empty());

            for(const ProbeCell& cell : taken)
            {
                outside += grids.find(cell) ? 0 : 1;
                twice += visited.insert(cell).second ? 0 : 1;
            }
        }

        CHECK(outside == 0);
        CHECK(twice == 0);
        CHECK(visited == wanted);
        CHECK(tour.getOpenCount() == 0);
    }

    TEST_CASE("Light tour: places at the edge of the grid wait for a stop that has them inside")
    {
        const ProbeTour::Area area{math::IVec3(12), 1.0f};

        ProbeTour tour;
        tour.start(std::vector<ProbeCell>{{0, {0, 0, 0}}, {0, {5, 0, 0}}}, {area}, math::Vec3(0.0f));

        REQUIRE(tour.goOn());
        CHECK(tour.takeCells() == std::vector<ProbeCell>{{0, {0, 0, 0}}});
        REQUIRE(tour.goOn());
        CHECK(tour.takeCells() == std::vector<ProbeCell>{{0, {5, 0, 0}}});
        CHECK_FALSE(tour.goOn());

        tour.stop();
        CHECK_FALSE(tour.isActive());
    }
} //namespace vlx::tests

#include "engine/cell_place.hpp"
#include "engine/present_cells.hpp"

#include "arrived_cells.hpp"
#include "probe_grid.hpp"
#include "scene_look.hpp"
#include "world_gaps.hpp"
#include "world_look.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <doctest/doctest.h>

#include <cstdint>
#include <optional>
#include <set>
#include <vector>

namespace vlx::tests
{
    using engine::ArrivedCells;
    using engine::CellPlace;
    using engine::PresentCells;
    using engine::ProbeGrid;
    using engine::SceneLook;
    using engine::WorldGaps;
    using engine::WorldLook;

    static constexpr CellPlace k_here{0, 0};
    static constexpr CellPlace k_there{5, 0};

    static SceneLook makeLookAt(uint64_t checksum, float x)
    {
        return SceneLook({{checksum, {math::Vec3(x), math::Vec3(x + 1.0f)}}});
    }

    static std::vector<float> findPlaces(const std::vector<math::AABB>& areas)
    {
        std::vector<float> places;

        for(const math::AABB& area : areas)
            places.push_back(area.min.x);

        return places;
    }

    static PresentCells::Cells makeCells(bool isHereComplete, bool isThereComplete)
    {
        return {{k_here, {math::AABB{math::Vec3(0.0f), math::Vec3(100.0f)}, isHereComplete}}, {k_there, {math::AABB{math::Vec3(640.0f, 0.0f, 0.0f), math::Vec3(740.0f, 10.0f, 100.0f)}, isThereComplete}}};
    }

    using Places = std::vector<float>;
    using Cells = std::set<CellPlace>;

    TEST_CASE("Saved light and cells: a cell that is not loaded is no change of the world")
    {
        const WorldLook saved(makeLookAt(1, 0.0f), {{k_here, makeLookAt(2, 10.0f)}, {k_there, makeLookAt(3, 650.0f)}});

        CHECK(saved.findDifferences(saved).empty());
        CHECK(saved.findDifferences(WorldLook(makeLookAt(1, 0.0f), {{k_here, makeLookAt(2, 10.0f)}, {k_there, std::nullopt}})).empty());
        CHECK(findPlaces(saved.findDifferences(WorldLook(makeLookAt(1, 0.0f), {{k_here, makeLookAt(4, 10.0f)}, {k_there, std::nullopt}}))) == Places{10.0f, 10.0f});
        CHECK(saved.findCellDifferences({{k_there, makeLookAt(3, 650.0f)}}).empty());
        CHECK(findPlaces(saved.findCellDifferences({{k_there, SceneLook()}})) == Places{650.0f});
    }

    TEST_CASE("Saved light and cells: new, deleted and never seen cells")
    {
        const WorldLook saved(makeLookAt(1, 0.0f), {{k_here, makeLookAt(2, 10.0f)}, {k_there, std::nullopt}});

        CHECK(saved.findDifferences(WorldLook(makeLookAt(1, 0.0f), {{k_here, makeLookAt(2, 10.0f)}, {k_there, makeLookAt(3, 650.0f)}})).empty());
        CHECK(findPlaces(saved.findDifferences(WorldLook(makeLookAt(1, 0.0f), {{k_there, std::nullopt}}))) == Places{10.0f});
        CHECK(findPlaces(saved.findDifferences(WorldLook(makeLookAt(1, 0.0f), {{k_here, makeLookAt(2, 10.0f)}, {k_there, std::nullopt}, {{9, 9}, makeLookAt(5, 1200.0f)}}))) == Places{1200.0f});
    }

    TEST_CASE("Saved light and cells: an object that only changed its cell is no change")
    {
        const WorldLook saved(SceneLook(), {{k_here, makeLookAt(2, 127.5f)}, {{1, 0}, SceneLook()}});

        CHECK(saved.findDifferences(WorldLook(SceneLook(), {{k_here, SceneLook()}, {{1, 0}, makeLookAt(2, 127.5f)}})).empty());
        CHECK(saved.findDifferences(WorldLook(makeLookAt(2, 127.5f), {{k_here, SceneLook()}, {{1, 0}, SceneLook()}})).empty());
    }

    TEST_CASE("Saved light and cells: an update keeps what is known about unloaded cells")
    {
        WorldLook look(makeLookAt(1, 0.0f), {{k_here, makeLookAt(2, 10.0f)}, {k_there, makeLookAt(3, 650.0f)}, {{9, 9}, makeLookAt(5, 1200.0f)}});
        look.update(WorldLook(makeLookAt(6, 0.0f), {{k_here, makeLookAt(7, 10.0f)}, {k_there, std::nullopt}, {{2, 2}, std::nullopt}}));

        CHECK(look.getAlways() == makeLookAt(6, 0.0f));
        REQUIRE(look.getCells().size() == 2);
        CHECK(look.getCells().at(k_here) == makeLookAt(7, 10.0f));
        CHECK(look.getCells().at(k_there) == makeLookAt(3, 650.0f));
        CHECK(look.flatten().getObjects().size() == 3);
    }

    TEST_CASE("Arrived cells: a cell counts as new for one frame, and only when nothing of it is missing")
    {
        PresentCells present;
        ArrivedCells arrived;

        const auto update = [&](const Cells& unfinished = {})
        {
            arrived.leave(present, false);
            arrived.arrive(present, unfinished);
        };

        present.set(makeCells(true, false));
        update();
        CHECK(arrived.getNew() == Cells{k_here});
        CHECK(arrived.contains(k_here));
        CHECK_FALSE(arrived.isTracked(k_here));
        CHECK_FALSE(arrived.contains(k_there));

        update();
        CHECK(arrived.getNew().empty());
        CHECK(arrived.isTracked(k_here));

        present.set(makeCells(true, true));
        update({k_there});
        CHECK(arrived.getNew().empty());
        update({k_there});
        CHECK_FALSE(arrived.contains(k_there));
        update();
        CHECK(arrived.getNew() == Cells{k_there});
        CHECK(arrived.getCount() == 2);

        present.set(makeCells(false, true));
        update();
        CHECK(arrived.getLeft() == Cells{k_here});
        CHECK_FALSE(arrived.contains(k_here));
        CHECK(arrived.isTracked(k_there));
        update();
        CHECK(arrived.getLeft().empty());
    }

    TEST_CASE("Arrived cells: another scene starts from the beginning")
    {
        PresentCells present;
        present.set(makeCells(true, true));

        ArrivedCells arrived;
        arrived.reset(present, {});
        CHECK(arrived.getNew().empty());
        CHECK(arrived.isTracked(k_here));
        CHECK(arrived.isTracked(k_there));

        arrived.leave(present, true);
        CHECK(arrived.getLeft() == Cells{k_here, k_there});
        arrived.arrive(present, {k_there});
        CHECK(arrived.getNew() == Cells{k_here});
    }

    TEST_CASE("Light probes and cells: photos near a missing cell are not complete")
    {
        constexpr float k_viewDistance = 200.0f;
        const math::AABB area{math::Vec3(400.0f, -50.0f, 0.0f), math::Vec3(600.0f, 50.0f, 100.0f)};

        PresentCells present;
        present.set(makeCells(true, false));
        ArrivedCells arrived;
        arrived.arrive(present, {});

        const WorldGaps empty = WorldGaps::find(present, arrived, area, k_viewDistance, [](const CellPlace&) { return false; });
        REQUIRE(empty.getAreas().size() == 1);
        CHECK(empty.contains({450.0f, 0.0f, 50.0f}));
        CHECK_FALSE(empty.contains({430.0f, 0.0f, 50.0f}));

        const WorldGaps hasFarVersion = WorldGaps::find(present, arrived, area, k_viewDistance, [](const CellPlace&) { return true; });
        CHECK_FALSE(hasFarVersion.contains({450.0f, 0.0f, 50.0f}));
        CHECK(hasFarVersion.contains({620.0f, 0.0f, 50.0f}));
        CHECK_FALSE(empty == hasFarVersion);

        const math::AABB farArea{math::Vec3(0.0f), math::Vec3(300.0f, 10.0f, 10.0f)};
        CHECK(WorldGaps::find(present, arrived, farArea, k_viewDistance, [](const CellPlace&) { return false; }).getAreas().empty());

        PresentCells withoutBounds;
        withoutBounds.set({{k_there, {}}});
        CHECK(WorldGaps::find(withoutBounds, {}, area, k_viewDistance, [](const CellPlace&) { return false; }).contains({600.0f, 40.0f, 60.0f}));
    }

    TEST_CASE("Light probes and cells: an incomplete photo is taken again as soon as its cell is there")
    {
        ProbeGrid grid;
        grid.reset({4, 1, 1}, 10.0f);
        grid.follow(math::Vec3(0.0f), true);

        const std::optional<uint32_t> near = grid.findSlot({0, 0, 0});
        const std::optional<uint32_t> far = grid.findSlot({1, 0, 0});
        REQUIRE(near.has_value());
        REQUIRE(far.has_value());

        for(const uint32_t slot : {*near, *far})
        {
            grid.markLooked(slot, 1.0);
            grid.markPlaced(slot);
            grid.markIncomplete(slot);
        }

        grid.finishIncomplete(WorldGaps({{math::Vec3(5.0f, -100.0f, -100.0f), math::Vec3(100.0f)}}));
        CHECK(grid.hasChanged(*near));
        CHECK(grid.needsPlaceCheck(*near));
        CHECK_FALSE(grid.hasChanged(*far));

        grid.markLooked(*near, 2.0);
        CHECK_FALSE(grid.isIncomplete(*near));
        CHECK_FALSE(grid.hasChanged(*near));

        grid.finishIncomplete(WorldGaps());
        CHECK_FALSE(grid.hasChanged(*near));
        CHECK(grid.hasChanged(*far));

        CHECK(grid.getBounds().min.x == doctest::Approx(-25.0f));
        CHECK(grid.getBounds().max.x == doctest::Approx(15.0f));
    }
} //namespace vlx::tests

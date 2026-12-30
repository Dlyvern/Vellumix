#include "remembered_areas.hpp"
#include "test_folder.hpp"
#include "test_input.hpp"
#include "world_map.hpp"
#include "world_picture.hpp"
#include "world_shapes.hpp"

#include "engine/asset_store.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/map_tile.hpp"
#include "engine/scene.hpp"

#include "vellumix/ui/root.hpp"

#include <doctest/doctest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using editor::MapTiles;
    using editor::RememberedArea;
    using editor::RememberedAreas;
    using editor::WorldMap;
    using editor::WorldPicture;
    using editor::WorldShapes;
    using engine::CellPlace;
    using engine::CellState;
    using engine::MapTile;
    using platform::Key;
    using platform::MouseButton;

    static math::AABB makeBox(math::Vec3 min, math::Vec3 max)
    {
        return {min, max};
    }

    TEST_CASE("Map tile: things from above, written as text and read again")
    {
        const math::AABB bounds = makeBox({-64.0f, 0.0f, -64.0f}, {64.0f, 14.0f, 64.0f});

        MapTile tile({0, 0});
        CHECK(tile.toText(bounds).empty());

        tile.add(makeBox({-64.0f, 0.0f, -64.0f}, {-56.0f, 14.0f, -56.0f}));
        tile.add(makeBox({-64.0f, 0.0f, -64.0f}, {-48.0f, 7.0f, -56.0f}));
        tile.add(makeBox({500.0f, 0.0f, 0.0f}, {510.0f, 90.0f, 10.0f}));
        tile.add(makeBox({-900.0f, 0.0f, -900.0f}, {900.0f, 1.0f, 900.0f}));

        CHECK(tile.getHeight(0, 0) == 14.0f);
        CHECK(tile.getHeight(1, 0) == 7.0f);
        CHECK_FALSE(tile.getHeight(2, 0));
        CHECK_FALSE(tile.getHeight(0, 1));

        const std::string text = tile.toText(bounds);
        CHECK(text.size() == static_cast<size_t>(MapTile::k_savedSide * MapTile::k_savedSide));
        CHECK(text.starts_with("f800"));
        CHECK(MapTile::fromText({0, 0}, text, bounds) == tile);
        CHECK(MapTile::fromText({0, 0}, "12", bounds) == MapTile({0, 0}));
        CHECK_FALSE(MapTile::fromText({0, 0}, std::string(text.size(), 'x'), bounds).getHeight(0, 0));
    }

    TEST_CASE("World shapes: every object is drawn into all cells it touches")
    {
        engine::AssetStore assets;
        engine::Mesh mesh;
        mesh.bounds = {math::Vec3(-4.0f), math::Vec3(4.0f)};
        const engine::MeshId cube = assets.add(std::move(mesh));

        engine::Scene scene("Test");

        const auto add = [&](math::Vec3 position)
        {
            engine::Entity entity = scene.createEntity();
            entity.transform().position = position;
            entity.add<engine::components::StaticMesh>({cube});
        };

        add({0.0f, 0.0f, 0.0f});
        add({64.0f, 10.0f, 0.0f});

        for(int i = 0; i < 1000; ++i)
            add({1280.0f, 0.0f, 0.0f});

        WorldShapes shapes(assets);
        CHECK_FALSE(shapes.update(std::chrono::steady_clock::time_point::max()));

        shapes.start(scene, 16);
        CHECK_FALSE(shapes.update(std::chrono::steady_clock::time_point::min()));
        CHECK(shapes.isBuilding());
        CHECK(shapes.getTiles().empty());

        CHECK(shapes.update(std::chrono::steady_clock::time_point::max()));
        CHECK_FALSE(shapes.isBuilding());

        const MapTiles& tiles = shapes.getTiles();
        REQUIRE(tiles.size() == 3);
        CHECK(tiles.at({0, 0}).getHeight(8, 8) == 4.0f);
        CHECK(tiles.at({0, 0}).getHeight(15, 8) == 14.0f);
        CHECK(tiles.at({1, 0}).getHeight(0, 8) == 14.0f);
        CHECK(tiles.contains({10, 0}));
    }

    TEST_CASE("World picture: one picture of all cells, bright is high")
    {
        CHECK_FALSE(WorldPicture({}, {}, {}).getBitmap());

        MapTiles tiles;
        MapTile low({0, 0});
        low.add(makeBox({-64.0f, 0.0f, -64.0f}, {0.0f, 1.0f, 0.0f}));
        MapTile high({2, 1}, 64);
        high.add(makeBox({200.0f, 0.0f, 70.0f}, {300.0f, 50.0f, 180.0f}));
        tiles.emplace(CellPlace{0, 0}, low);
        tiles.emplace(CellPlace{2, 1}, high);

        const WorldPicture picture(tiles, {10, 20, 30}, {210, 220, 230});
        const ui::Bitmap* bitmap = picture.getBitmap();
        REQUIRE(bitmap);
        CHECK(bitmap->getWidth() == 3 * 64);
        CHECK(bitmap->getHeight() == 2 * 64);
        CHECK(picture.getCorner() == math::Vec2(-64.0f));
        CHECK(picture.getSize() == math::Vec2(384.0f, 256.0f));

        const auto getPixel = [&](uint32_t x, uint32_t y)
        {
            const uint8_t* pixel = &bitmap->getPixels()[(static_cast<size_t>(y) * bitmap->getWidth() + x) * 4];
            return ui::Color{pixel[0], pixel[1], pixel[2], pixel[3]};
        };

        CHECK(getPixel(0, 0) == ui::Color{10, 20, 30, 255});
        CHECK(getPixel(63, 63).a == 0);
        CHECK(getPixel(100, 10).a == 0);
        CHECK(getPixel(160, 100) == ui::Color{210, 220, 230, 255});

        tiles.emplace(CellPlace{100'000, 0}, MapTile({100'000, 0}));
        const WorldPicture wide(tiles, {}, {});
        REQUIRE(wide.getBitmap());
        CHECK(wide.getBitmap()->getWidth() <= 1024);
    }

    class MapTester
    {
    public:
        MapTester()
        {
            m_root.setLayout({ui::Direction::Column});
            m_root.setSize({400.0f, 400.0f});
            map = &m_root.add<WorldMap>();
            map->setStretch(1.0f);

            WorldMap::Cells cells;

            for(int32_t z = 0; z < 4; ++z)
            {
                for(int32_t x = 0; x < 4; ++x)
                    cells.emplace(CellPlace{x, z}, CellState::Loaded);
            }

            map->setCells(cells);
            update();
        }

        math::Vec2 findMiddle(CellPlace place) const
        {
            return map->toPoint(place.getCorner() + CellPlace::k_size * 0.5f);
        }

        void drag(CellPlace from, CellPlace to)
        {
            step([&] { m_input.moveMouse(findMiddle(from)); });
            step([&] { m_input.press(MouseButton::Left); });
            step([&] { m_input.moveMouse(findMiddle(to)); });
            step([&] { m_input.release(MouseButton::Left); });
        }

        void hold(Key key)
        {
            step([&] { m_input.press(key); });
        }

        void turnWheel(math::Vec2 point, float delta)
        {
            step([&] { m_input.moveMouse(point); });
            step([&] { m_input.turnWheel(delta); });
        }

        void update()
        {
            step([] {});
        }

        WorldMap* map{nullptr};

    private:
        template<typename Fn>
        void step(Fn&& change)
        {
            m_input.beginFrame();
            change();
            m_root.handleInput(m_input.get());
        }

        platform::TestInput m_input;
        ui::Root m_root;
    };

    TEST_CASE("World map: a drag selects cells, Ctrl adds and takes away")
    {
        MapTester tester;
        int changeCount = 0;
        tester.map->onSelectionChanged = [&] { ++changeCount; };

        tester.drag({1, 1}, {2, 1});
        CHECK(tester.map->getSelected() == std::set<CellPlace>{{1, 1}, {2, 1}});
        CHECK(changeCount == 1);

        tester.drag({3, 3}, {3, 3});
        CHECK(tester.map->getSelected() == std::set<CellPlace>{{3, 3}});

        tester.hold(Key::LeftControl);
        tester.drag({0, 0}, {0, 0});
        CHECK(tester.map->getSelected() == std::set<CellPlace>{{0, 0}, {3, 3}});

        tester.drag({0, 0}, {1, 1});
        CHECK(tester.map->getSelected().size() == 5);

        WorldMap::Cells fewer;
        fewer.emplace(CellPlace{0, 0}, CellState::Unloaded);
        tester.map->setCells(fewer);
        CHECK(tester.map->getSelected() == std::set<CellPlace>{{0, 0}});
    }

    TEST_CASE("World map: the wheel keeps the place under the mouse, a double click visits it")
    {
        constexpr math::Vec2 k_mouse(250.0f, 170.0f);

        MapTester tester;
        const math::Vec2 world = tester.map->toWorld(k_mouse);
        tester.turnWheel(k_mouse, 2.0f);
        CHECK(tester.map->toWorld(k_mouse).x == doctest::Approx(world.x));
        CHECK(tester.map->toWorld(k_mouse).y == doctest::Approx(world.y));

        std::optional<math::Vec2> visited;
        tester.map->onVisited = [&](math::Vec2 place) { visited = place; };
        tester.drag({1, 1}, {1, 1});
        CHECK_FALSE(visited);
        tester.drag({1, 1}, {1, 1});
        REQUIRE(visited);
        CHECK(CellPlace::find({visited->x, 0.0f, visited->y}) == CellPlace{1, 1});
    }

    TEST_CASE("Remembered areas: every scene has its own cells and its own view")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "Editor" / "worlds.json";
        const engine::assets::AssetId first{1};
        const engine::assets::AssetId second{2};
        const RememberedArea area{{{0, 0}, {-3, 12}}, {{1.5f, 2.0f, -900.25f}, 30.0f, -10.5f}};

        const RememberedAreas areas(file);
        CHECK_FALSE(areas.find(first));

        areas.remember(first, area);
        areas.remember(second, {});
        CHECK(areas.find(first) == area);
        CHECK(RememberedAreas(file).find(first) == area);
        CHECK(areas.find(second) == RememberedArea{});

        folder.write("Editor/worlds.json", "{\"0000000000000001\": {\"cells\": 5}, ");
        CHECK_FALSE(areas.find(first));
        areas.remember(first, area);
        CHECK(areas.find(first) == area);

        const RememberedAreas nowhere({});
        nowhere.remember(first, area);
        CHECK_FALSE(nowhere.find(first));
    }

    TEST_CASE("Scene cells: names of cells can be read again")
    {
        CHECK(CellPlace::fromName("-10_2") == CellPlace{-10, 2});
        CHECK(CellPlace::fromName("0_0") == CellPlace{0, 0});
        CHECK_FALSE(CellPlace::fromName(""));
        CHECK_FALSE(CellPlace::fromName("3"));
        CHECK_FALSE(CellPlace::fromName("3_"));
        CHECK_FALSE(CellPlace::fromName("a_b"));
        CHECK_FALSE(CellPlace::fromName("1_2_3"));

        const CellPlace place{1, -1};
        CHECK(place.getCorner() == math::Vec2(64.0f, -192.0f));
        CHECK(place.getDistance({100.0f, 500.0f, -100.0f}) == 0.0f);
        CHECK(place.getDistance({61.0f, 0.0f, -60.0f}) == 5.0f);
    }
} //namespace vlx::tests

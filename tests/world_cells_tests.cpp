#include "test_folder.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/components/always_loaded.hpp"
#include "engine/components/camera.hpp"
#include "engine/components/missing_mesh.hpp"
#include "engine/components/name.hpp"
#include "engine/components/saved_object.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/scene.hpp"
#include "engine/streaming/file_streamer.hpp"
#include "engine/world_cells.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using engine::CellPlace;
    using engine::CellState;
    using engine::Entity;
    using engine::WorldCells;

    class TestWorld
    {
    public:
        static constexpr CellPlace k_near{0, 0};
        static constexpr CellPlace k_far{8, 0};
        static constexpr float k_farX = 1024.0f;

        TestWorld() : m_cube(addCube(m_assets)), m_scene("Main"), m_cells(m_streamer, m_assets, m_database, {[this](engine::Primitive) { return m_cube; }, [this](std::span<const engine::assets::AssetId> models) { m_requested.push_back({models.begin(), models.end()}); }, [] {}, [](std::span<const Entity>) {}, [this](Entity entity) { return m_isLoading && entity.get<engine::components::MissingMesh>(); }})
        {
            m_cells.setScene(&m_scene);
        }

        Entity addGroup(const std::string& name, float x, Entity parent = {})
        {
            Entity entity = m_scene.createEntity();
            entity.setParent(parent);
            entity.add<engine::components::Name>({name});
            entity.transform().position = {x, 0.0f, 0.0f};
            return entity;
        }

        Entity add(const std::string& name, float x, Entity parent = {})
        {
            Entity entity = addGroup(name, x, parent);
            entity.add<engine::components::StaticMesh>({m_cube});
            return entity;
        }

        Entity find(const std::string& name)
        {
            Entity found;

            m_scene.eachEntity([&](Entity entity)
            {
                if(entity.get<engine::components::Name>()->value == name)
                    found = entity;
            });

            return found;
        }

        std::vector<std::string> getRoots()
        {
            std::vector<std::string> names;
            m_scene.eachRoot([&](Entity entity) { names.push_back(entity.get<engine::components::Name>()->value); });
            return names;
        }

        void load(CellPlace place)
        {
            m_cells.load({&place, 1});
            m_cells.finish();
        }

        void unload(CellPlace place)
        {
            m_cells.unload({&place, 1});
            m_cells.finish();
        }

        engine::Scene& getScene()
        {
            return m_scene;
        }

        WorldCells& getCells()
        {
            return m_cells;
        }

        void setLoading(bool isLoading)
        {
            m_isLoading = isLoading;
        }

        bool isPresent(const CellPlace& place) const
        {
            return m_scene.getPresentCells().isComplete(place);
        }

        std::vector<std::vector<engine::assets::AssetId>> takeRequestedModels()
        {
            return std::exchange(m_requested, {});
        }

    private:
        static engine::MeshId addCube(engine::AssetStore& assets)
        {
            engine::Mesh mesh;
            mesh.name = "Cube";
            mesh.primitive = engine::Primitive::Cube;
            mesh.bounds = {math::Vec3(-1.0f), math::Vec3(1.0f)};
            return assets.add(std::move(mesh));
        }

        engine::AssetStore m_assets;
        engine::assets::AssetDatabase m_database;
        engine::FileStreamer m_streamer{2};
        engine::MeshId m_cube;
        std::vector<std::vector<engine::assets::AssetId>> m_requested;
        bool m_isLoading{false};
        engine::Scene m_scene;
        WorldCells m_cells;
    };

    static std::string readText(const std::filesystem::path& file)
    {
        std::ifstream stream(file);
        return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    }

    static std::vector<std::string> openRoots(const std::filesystem::path& scene)
    {
        TestWorld world;
        REQUIRE(world.getCells().open(scene));
        CHECK(world.getCells().isComplete());
        CHECK_FALSE(world.getCells().isModified());
        return world.getRoots();
    }

    using Names = std::vector<std::string>;

    TEST_CASE("World cells: an unloaded cell comes back the same, at the same place in the list")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "world.vlxscene";

        TestWorld world;
        world.add("A", TestWorld::k_farX);
        world.add("B", 0.0f);
        const Entity house = world.add("C", TestWorld::k_farX + 5.0f);
        world.add("Window", 2.0f, house);
        world.add("Door", 1.0f, house);
        world.add("D", 3.0f);
        CHECK(world.getCells().isModified());
        CHECK(world.getCells().getCells().empty());

        REQUIRE(world.getCells().save(file));
        CHECK_FALSE(world.getCells().isModified());
        REQUIRE(world.getCells().getCells().size() == 2);
        CHECK(world.getCells().isComplete());

        world.unload(TestWorld::k_far);
        CHECK(world.getRoots() == Names{"B", "D"});
        CHECK(world.getCells().getState(TestWorld::k_far) == CellState::Unloaded);
        CHECK_FALSE(world.getCells().isComplete());
        CHECK_FALSE(world.getCells().isModified());
        CHECK(world.getCells().takeUnloaded());
        CHECK_FALSE(world.getCells().takeUnloaded());

        world.load(TestWorld::k_far);
        CHECK(world.getRoots() == Names{"A", "B", "C", "D"});
        CHECK(world.find("Window").getSiblingIndex() == 0);
        CHECK(world.find("Door").getSiblingIndex() == 1);
        CHECK(world.find("Door").getWorldPosition().x == doctest::Approx(TestWorld::k_farX + 6.0f));
        CHECK(world.find("Door").get<engine::components::StaticMesh>());
        CHECK(world.getCells().isComplete());
        CHECK_FALSE(world.getCells().isModified());
    }

    TEST_CASE("World cells: saving keeps the files of unloaded cells")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "world.vlxscene";
        const std::filesystem::path farFile = folder.getPath() / "world.cells" / "8_0.vlxcell";

        TestWorld world;
        world.add("A", 0.0f);
        world.add("B", TestWorld::k_farX);
        REQUIRE(world.getCells().save(file));
        const std::string text = readText(farFile);

        world.unload(TestWorld::k_far);
        world.find("A").transform().position.y = 5.0f;
        world.add("C", 1.0f);
        CHECK(world.getCells().isModified());
        REQUIRE(world.getCells().save(file));
        CHECK_FALSE(world.getCells().isModified());
        CHECK(world.getCells().getState(TestWorld::k_far) == CellState::Unloaded);
        CHECK(readText(farFile) == text);
        CHECK(openRoots(file) == Names{"A", "B", "C"});

        const std::filesystem::path copy = folder.getPath() / "copy.vlxscene";
        REQUIRE(world.getCells().save(copy));
        CHECK(openRoots(copy) == Names{"A", "B", "C"});

        world.load(TestWorld::k_far);
        CHECK(world.getRoots() == Names{"A", "B", "C"});
        CHECK_FALSE(world.getCells().isModified());
    }

    TEST_CASE("World cells: an object that moved into an unloaded cell is saved together with the objects of that cell")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "world.vlxscene";

        TestWorld world;
        world.add("A", 0.0f);
        world.add("B", 1.0f);
        world.add("C", TestWorld::k_farX);
        REQUIRE(world.getCells().save(file));

        world.unload(TestWorld::k_far);
        world.find("A").transform().position.x = TestWorld::k_farX;
        REQUIRE(world.getCells().save(file));
        CHECK(world.getCells().getState(TestWorld::k_far) == CellState::Loaded);
        CHECK_FALSE(world.getCells().isModified());
        CHECK(openRoots(file) == Names{"A", "B", "C"});

        world.unload(TestWorld::k_far);
        CHECK(world.getRoots() == Names{"B"});
    }

    TEST_CASE("World cells: a group with children in an unloaded cell can be moved and deleted")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "world.vlxscene";

        TestWorld world;
        const Entity group = world.addGroup("Group", 0.0f);
        world.add("Near", 1.0f, group);
        world.add("Far", TestWorld::k_farX, group);
        world.add("Other", TestWorld::k_farX);
        REQUIRE(world.getCells().save(file));

        world.unload(TestWorld::k_far);
        REQUIRE(world.find("Group").isValid());
        CHECK_FALSE(world.find("Far").isValid());

        SUBCASE("Moved")
        {
            world.find("Group").transform().position.x = 200.0f;
            REQUIRE(world.getCells().save(file));

            TestWorld opened;
            REQUIRE(opened.getCells().open(file));
            CHECK(opened.find("Near").getWorldPosition().x == doctest::Approx(201.0f));
            CHECK(opened.find("Far").getWorldPosition().x == doctest::Approx(TestWorld::k_farX + 200.0f));
            CHECK(opened.find("Other").getWorldPosition().x == doctest::Approx(TestWorld::k_farX));
        }

        SUBCASE("Deleted")
        {
            world.find("Group").destroy();
            REQUIRE(world.getCells().save(file));
            CHECK(openRoots(file) == Names{"Other"});
        }

        SUBCASE("Deleted, then the cell is loaded")
        {
            world.find("Group").destroy();
            world.load(TestWorld::k_far);
            CHECK(world.getRoots() == Names{"Other"});
            CHECK(world.getCells().isModified());

            world.unload(TestWorld::k_far);
            CHECK(world.getCells().getRefused() == std::vector{TestWorld::k_far});

            REQUIRE(world.getCells().save(file));
            CHECK(openRoots(file) == Names{"Other"});
        }
    }

    TEST_CASE("World cells: saving loads no cell of a group that stays where it is")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "world.vlxscene";

        TestWorld world;
        const Entity group = world.addGroup("Group", 0.0f);
        world.add("Near", 1.0f, group);
        world.add("Far", TestWorld::k_farX, group);
        REQUIRE(world.getCells().save(file));
        world.unload(TestWorld::k_far);

        for(float height : {1.0f, 2.0f, 3.0f})
        {
            world.find("Near").transform().position.y = height;
            REQUIRE(world.getCells().save(file));
            CHECK(world.getCells().getState(TestWorld::k_far) == CellState::Unloaded);
        }

        world.load(TestWorld::k_far);
        CHECK(world.find("Far").getParent() == world.find("Group"));
        CHECK_FALSE(world.getCells().isModified());
    }

    TEST_CASE("World cells: a cell with unsaved changes stays loaded")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "world.vlxscene";

        TestWorld world;
        world.add("A", 0.0f);
        const Entity far = world.add("B", TestWorld::k_farX);
        world.add("Child", 1.0f, far);
        REQUIRE(world.getCells().save(file));

        SUBCASE("A moved object")
        {
            world.find("B").transform().position.y = 2.0f;
        }

        SUBCASE("A deleted object")
        {
            world.find("Child").destroy();
        }

        SUBCASE("A new child")
        {
            world.add("New", 1.0f, world.find("B"));
        }

        SUBCASE("An object that left its group")
        {
            world.find("Child").setParent({});
        }

        const uint32_t count = world.getScene().getEntityCount();
        world.unload(TestWorld::k_far);
        CHECK(world.getScene().getEntityCount() == count);
        CHECK(world.getCells().getState(TestWorld::k_far) == CellState::Loaded);
        CHECK(world.getCells().getRefused() == std::vector{TestWorld::k_far});

        REQUIRE(world.getCells().save(file));
        CHECK(world.getCells().getRefused().empty());
        world.unload(TestWorld::k_far);
        CHECK(world.getCells().getRefused().empty());
        CHECK(world.getRoots() == Names{"A"});
    }

    TEST_CASE("World cells: only the chosen cells are opened")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "world.vlxscene";

        TestWorld world;
        world.add("A", 0.0f);
        world.add("B", TestWorld::k_farX);
        const Entity group = world.addGroup("Group", 0.0f);
        world.add("Near", 2.0f, group);
        world.add("Far", TestWorld::k_farX, group);

        Entity camera = world.addGroup("Camera", TestWorld::k_farX + 3.0f);
        camera.add<engine::components::Camera>();
        world.getScene().setActiveCamera(camera);

        Entity tower = world.add("Tower", TestWorld::k_farX);
        tower.add<engine::components::AlwaysLoaded>();
        world.add("Clock", 1.0f, tower);
        REQUIRE(world.getCells().save(file));

        const auto chooseNear = [](const engine::WorldStart& start) -> std::vector<CellPlace>
        {
            CHECK(start.cells.size() == 2);
            REQUIRE(start.camera);
            CHECK((*start.camera)[3].x == doctest::Approx(TestWorld::k_farX + 3.0f));
            return {TestWorld::k_near, {500, 500}};
        };

        TestWorld opened;

        SUBCASE("Usual")
        {
            REQUIRE(opened.getCells().open(file, chooseNear));
            CHECK(opened.getRoots() == Names{"A", "Group", "Camera", "Tower"});
            CHECK(opened.find("Clock").isValid());
            CHECK(opened.find("Tower").get<engine::components::AlwaysLoaded>());
            CHECK_FALSE(opened.find("Far").isValid());
            CHECK(opened.getScene().getActiveCamera() == opened.find("Camera"));
            CHECK_FALSE(opened.getCells().isModified());

            opened.load(TestWorld::k_far);
            CHECK(opened.getRoots() == Names{"A", "B", "Group", "Camera", "Tower"});
            CHECK(opened.find("Far").getParent() == opened.find("Group"));
            CHECK_FALSE(opened.getCells().isModified());
        }

        SUBCASE("A cell without a list of its groups is always opened")
        {
            nlohmann::json main = nlohmann::json::parse(readText(file));

            for(nlohmann::json& cell : main.at("cells").at("list"))
                cell.erase("groups");

            std::ofstream(file) << main.dump(4);
            REQUIRE(opened.getCells().open(file, chooseNear));
            CHECK(opened.getCells().isComplete());

            opened.unload(TestWorld::k_far);
            CHECK_FALSE(opened.find("Far").isValid());
            opened.find("Group").transform().position.x = 200.0f;
            REQUIRE(opened.getCells().save(file));

            TestWorld again;
            REQUIRE(again.getCells().open(file));
            CHECK(again.find("Far").getWorldPosition().x == doctest::Approx(TestWorld::k_farX + 200.0f));
        }
    }

    TEST_CASE("World cells: new objects are numbered behind the objects of unloaded cells")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "world.vlxscene";

        TestWorld world;
        world.add("A", 0.0f);
        world.add("B", TestWorld::k_farX);
        world.add("C", TestWorld::k_farX);
        REQUIRE(world.getCells().save(file));

        world.unload(TestWorld::k_far);
        world.add("D", 0.0f);
        REQUIRE(world.getCells().save(file));

        world.load(TestWorld::k_far);
        CHECK(world.getRoots() == Names{"A", "B", "C", "D"});
        CHECK_FALSE(world.getCells().isModified());
        CHECK(openRoots(file) == Names{"A", "B", "C", "D"});
    }

    TEST_CASE("World cells: new objects ask for their models in the frame in which they appear")
    {
        constexpr engine::assets::AssetId k_model{7};

        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "world.vlxscene";

        TestWorld world;

        for(int i = 0; i < 5000; ++i)
            world.addGroup("Tree", TestWorld::k_farX).add<engine::components::MissingMesh>({k_model, "Tree", "tree.fbx"});

        REQUIRE(world.getCells().save(file));
        world.unload(TestWorld::k_far);
        REQUIRE(world.getScene().getEntityCount() == 0);
        world.takeRequestedModels();

        world.getCells().load({&TestWorld::k_far, 1});
        uint32_t count = 0;

        while(world.getCells().isBusy())
        {
            world.getCells().update();

            const uint32_t newCount = world.getScene().getEntityCount();
            const auto requested = world.takeRequestedModels();
            REQUIRE(requested.size() == (newCount > count ? 1 : 0));

            if(!requested.empty())
                REQUIRE(requested.front() == std::vector{k_model});

            count = newCount;
        }

        CHECK(count == 5000);
    }

    TEST_CASE("World cells: the scene knows which of its cells are there completely")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "world.vlxscene";

        TestWorld world;
        world.add("A", 0.0f);
        world.add("B", TestWorld::k_farX);
        CHECK(world.getScene().getPresentCells().getAll().empty());

        REQUIRE(world.getCells().save(file));
        CHECK(world.isPresent(TestWorld::k_near));
        CHECK(world.isPresent(TestWorld::k_far));
        CHECK(world.getScene().getPresentCells().getAssignment() == 1);
        CHECK(world.find("B").get<engine::components::SavedObject>()->cell == TestWorld::k_far);

        const auto& cells = world.getScene().getPresentCells().getAll();
        REQUIRE(cells.at(TestWorld::k_far).bounds.has_value());
        CHECK(cells.at(TestWorld::k_far).bounds->min.x == doctest::Approx(TestWorld::k_farX - 1.0f));

        const uint64_t revision = world.getScene().getPresentCells().getRevision();
        world.getCells().update();
        CHECK(world.getScene().getPresentCells().getRevision() == revision);

        world.unload(TestWorld::k_far);
        world.getCells().update();
        CHECK(world.isPresent(TestWorld::k_near));
        CHECK_FALSE(world.isPresent(TestWorld::k_far));
        CHECK(world.getScene().getPresentCells().getAll().size() == 2);

        world.load(TestWorld::k_far);
        world.getCells().update();
        CHECK(world.isPresent(TestWorld::k_far));
        CHECK(world.find("B").get<engine::components::SavedObject>()->cell == TestWorld::k_far);

        world.find("B").transform().position.x = 1.0f;
        REQUIRE(world.getCells().save(file));
        CHECK(world.find("B").get<engine::components::SavedObject>()->cell == TestWorld::k_near);
        CHECK(world.getScene().getPresentCells().getAll().size() == 1);

        world.getCells().setScene(nullptr);
        world.getScene().clear();
        CHECK(world.getScene().getPresentCells().getAll().empty());
    }

    TEST_CASE("World cells: a cell whose models still load is not there yet")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "world.vlxscene";

        TestWorld world;
        world.add("A", 0.0f);
        world.addGroup("Tree", TestWorld::k_farX).add<engine::components::MissingMesh>({engine::assets::AssetId{7}, "Tree", "tree.fbx"});
        REQUIRE(world.getCells().save(file));
        world.unload(TestWorld::k_far);

        world.setLoading(true);
        world.load(TestWorld::k_far);
        world.getCells().update();
        CHECK(world.getCells().getState(TestWorld::k_far) == CellState::Loaded);
        CHECK_FALSE(world.isPresent(TestWorld::k_far));
        CHECK(world.isPresent(TestWorld::k_near));

        world.setLoading(false);
        world.getCells().update();
        CHECK(world.isPresent(TestWorld::k_far));

        TestWorld opened;
        opened.setLoading(true);
        REQUIRE(opened.getCells().open(file));
        opened.getCells().update();
        CHECK(opened.isPresent(TestWorld::k_near));
        CHECK_FALSE(opened.isPresent(TestWorld::k_far));

        opened.setLoading(false);
        opened.getCells().update();
        CHECK(opened.isPresent(TestWorld::k_far));
    }

    TEST_CASE("World cells: a damaged cell stays unloaded and its file is not touched")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "world.vlxscene";
        const std::filesystem::path farFile = folder.getPath() / "world.cells" / "8_0.vlxcell";

        TestWorld world;
        world.add("A", 0.0f);
        world.add("B", TestWorld::k_farX);
        REQUIRE(world.getCells().save(file));
        world.unload(TestWorld::k_far);

        const std::string text = readText(farFile);
        folder.write("world.cells/8_0.vlxcell", "{\"formatVersion\": 2, \"entities\": [{");
        const std::string damaged = readText(farFile);

        world.load(TestWorld::k_far);
        CHECK(world.getCells().getDamaged() == std::vector{TestWorld::k_far});
        CHECK(world.getCells().getState(TestWorld::k_far) == CellState::Unloaded);
        CHECK(world.getRoots() == Names{"A"});

        world.find("A").transform().position.y = 1.0f;
        REQUIRE(world.getCells().save(file));
        CHECK(readText(farFile) == damaged);

        world.find("A").transform().position.x = TestWorld::k_farX;
        CHECK_FALSE(world.getCells().save(file));
        CHECK(readText(farFile) == damaged);

        std::ofstream(farFile) << text;
        world.load(TestWorld::k_far);
        CHECK(world.getCells().getDamaged().empty());
        CHECK(world.getRoots() == Names{"A", "B"});
        REQUIRE(world.getCells().save(file));
        CHECK(openRoots(file) == Names{"A", "B"});
    }

    TEST_CASE("World cells: opening a broken scene keeps the scene that is open")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.write("broken.vlxscene", R"({"formatVersion": 2, "entities": [{"id": "1"}]})");

        TestWorld world;
        world.add("A", 0.0f);
        CHECK_FALSE(world.getCells().open(file));
        CHECK(world.getRoots() == Names{"A"});
        CHECK(world.getCells().isModified());

        CHECK_FALSE(world.getCells().open(folder.write("new.vlxscene", R"({"formatVersion": 99, "entities": []})")));
        CHECK(world.getRoots() == Names{"A"});
    }
} //namespace vlx::tests

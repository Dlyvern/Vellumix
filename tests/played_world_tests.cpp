#include "test_folder.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/components/camera.hpp"
#include "engine/components/missing_mesh.hpp"
#include "engine/components/name.hpp"
#include "engine/components/physics.hpp"
#include "engine/components/saved_object.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/played_world.hpp"
#include "engine/scene.hpp"
#include "engine/streaming/file_streamer.hpp"
#include "engine/world_cells.hpp"

#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <span>
#include <string>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using engine::CellPlace;
    using engine::CellState;
    using engine::Entity;
    using engine::PlayedWorld;
    using engine::WorldCells;

    class TestPlay
    {
    public:
        static constexpr float k_farX = 1024.0f;
        static constexpr CellPlace k_far{8, 0};

        TestPlay() : m_cube(addCube(m_assets)), m_edited("Main"), m_cells(m_streamer, m_assets, m_database, {[this](engine::Primitive) { return m_cube; }, [](std::span<const engine::assets::AssetId>) {}, [] {}, [this](std::span<const Entity> entities) { loadFor(entities); }, [this](Entity entity) { return isLoadingFor(entity); }}), m_played(m_streamer, {[this](engine::Primitive) { return m_cube; }, [this](std::span<const Entity> entities) { loadFor(entities); }, [this](Entity entity) { return isLoadingFor(entity); }})
        {
            m_cells.setScene(&m_edited);
        }

        Entity addGroup(const std::string& name, float x, Entity parent = {})
        {
            Entity entity = m_edited.createEntity();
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

        Entity addModel(const std::string& name, float x, engine::assets::AssetId model)
        {
            Entity entity = addGroup(name, x);
            entity.add<engine::components::MissingMesh>({model, "Mesh", ""});
            return entity;
        }

        void saveWithoutFar()
        {
            REQUIRE(m_cells.save(m_folder.getPath() / "world.vlxscene"));
            m_cells.unload({&k_far, 1});
            m_cells.finish();
            REQUIRE(m_cells.getState(k_far) == CellState::Unloaded);
        }

        void start(float x = 0.0f)
        {
            std::vector<engine::PlayedCell> cells = m_cells.findPlayedCells();
            m_copy = m_edited.clone();
            m_played.start(*m_copy, std::move(cells), {x, 0.0f, 0.0f});
        }

        void update(float x)
        {
            m_played.update({x, 0.0f, 0.0f});
        }

        void goTo(float x)
        {
            constexpr int k_maxFrames = 2000;
            update(x);

            for(int i = 0; i < k_maxFrames && m_played.isBusy(); ++i)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                update(x);
            }

            REQUIRE_FALSE(m_played.isBusy());

            for(int i = 0; i < 10; ++i)
                update(x);
        }

        Entity find(const std::string& name)
        {
            Entity found;

            m_copy->eachEntity([&](Entity entity)
            {
                if(const auto* known = entity.get<engine::components::Name>(); known && known->value == name)
                    found = entity;
            });

            return found;
        }

        std::vector<std::string> getRoots()
        {
            std::vector<std::string> names;
            m_copy->eachRoot([&](Entity entity) { names.push_back(entity.get<engine::components::Name>()->value); });
            return names;
        }

        bool isPresent(const CellPlace& place) const
        {
            return m_copy->getPresentCells().isComplete(place);
        }

        bool isWaiting(float x) const
        {
            return m_played.isWaiting({x, 0.0f, 0.0f});
        }

        std::filesystem::path getCellFile() const
        {
            return m_folder.getPath() / "world.cells" / "8_0.vlxcell";
        }

        engine::Scene& getEdited()
        {
            return m_edited;
        }

        engine::Scene& getCopy()
        {
            return *m_copy;
        }

        PlayedWorld& getWorld()
        {
            return m_played;
        }

        void finishModel(engine::assets::AssetId model)
        {
            m_loaded.insert(model);
        }

        void failModel(engine::assets::AssetId model)
        {
            m_failed.insert(model);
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

        void loadFor(std::span<const Entity> entities)
        {
            for(Entity entity : entities)
            {
                const auto* missing = entity.get<engine::components::MissingMesh>();

                if(!missing || !m_loaded.contains(missing->asset))
                    continue;

                entity.remove<engine::components::MissingMesh>();
                entity.add<engine::components::StaticMesh>({m_cube});
            }
        }

        bool isLoadingFor(Entity entity)
        {
            const auto* missing = entity.get<engine::components::MissingMesh>();
            return missing && !m_loaded.contains(missing->asset) && !m_failed.contains(missing->asset);
        }

        TestFolder m_folder;
        engine::AssetStore m_assets;
        engine::assets::AssetDatabase m_database;
        engine::FileStreamer m_streamer{2};
        engine::MeshId m_cube;
        std::unordered_set<engine::assets::AssetId> m_loaded;
        std::unordered_set<engine::assets::AssetId> m_failed;
        engine::Scene m_edited;
        WorldCells m_cells;
        std::unique_ptr<engine::Scene> m_copy;
        PlayedWorld m_played;
    };

    using Names = std::vector<std::string>;

    TEST_CASE("Played world: objects load around the viewer and leave behind it, without saving the scene first")
    {
        TestPlay play;
        play.add("A", TestPlay::k_farX);
        play.add("B", 0.0f);
        const Entity house = play.add("C", TestPlay::k_farX + 5.0f);
        play.add("Window", 2.0f, house);
        play.add("Door", 1.0f, house);
        play.add("D", 3.0f);

        play.start();
        CHECK(play.getRoots() == Names{"B", "D"});
        CHECK(play.getEdited().getEntityCount() == 6);
        CHECK_FALSE(play.isWaiting(0.0f));
        CHECK(play.isWaiting(TestPlay::k_farX));

        play.goTo(TestPlay::k_farX);
        CHECK(play.getRoots() == Names{"A", "C"});
        CHECK_FALSE(play.isWaiting(TestPlay::k_farX));
        CHECK(play.find("Window").getSiblingIndex() == 0);
        CHECK(play.find("Door").getSiblingIndex() == 1);
        CHECK(play.find("Door").getWorldPosition().x == doctest::Approx(TestPlay::k_farX + 6.0f));
        CHECK(play.find("Door").get<engine::components::StaticMesh>()->mesh.valid());

        play.goTo(512.0f);
        CHECK(play.getCopy().getEntityCount() == 0);

        play.goTo(0.0f);
        CHECK(play.getRoots() == Names{"B", "D"});
        CHECK(play.getEdited().getEntityCount() == 6);
    }

    TEST_CASE("Played world: a cell that the editor did not load comes from its file")
    {
        TestPlay play;
        play.add("A", TestPlay::k_farX);
        const Entity town = play.addGroup("Town", 0.0f);
        play.add("B", 0.0f, town);
        play.add("C", TestPlay::k_farX, town);
        play.add("D", TestPlay::k_farX + 1.0f, play.add("E", 1.0f, town));
        play.saveWithoutFar();
        play.start();
        CHECK(play.getRoots() == Names{"Town"});

        for(int round = 0; round < 2; ++round)
        {
            play.goTo(TestPlay::k_farX);
            CHECK(play.getRoots() == Names{"A", "Town"});
            REQUIRE(play.find("C").isValid());
            CHECK(play.find("C").getParent() == play.find("Town"));
            CHECK(play.find("C").get<engine::components::StaticMesh>()->mesh.valid());
            CHECK_FALSE(play.find("B").isValid());

            play.goTo(0.0f);
            CHECK(play.getRoots() == Names{"Town"});
            CHECK(play.find("B").getParent() == play.find("Town"));
            CHECK_FALSE(play.find("C").isValid());
        }
    }

    TEST_CASE("Played world: a group in one cell leaves and comes back with its objects")
    {
        TestPlay play;
        const Entity town = play.addGroup("Town", TestPlay::k_farX);
        play.add("A", 0.0f, town);
        play.add("B", 1.0f, town);
        play.start(TestPlay::k_farX);
        CHECK(play.getCopy().getEntityCount() == 3);

        play.goTo(0.0f);
        CHECK(play.getCopy().getEntityCount() == 0);

        play.goTo(TestPlay::k_farX);
        CHECK(play.getCopy().getEntityCount() == 3);
        CHECK(play.find("Town").getChildCount() == 2);
        CHECK(play.find("B").getWorldPosition().x == doctest::Approx(TestPlay::k_farX + 1.0f));
    }

    TEST_CASE("Played world: an object that came along stays until it is far away itself")
    {
        TestPlay play;
        play.add("Ball", 0.0f);
        play.add("Stone", 0.0f);
        play.start();

        play.find("Ball").transform().position.x = TestPlay::k_farX;
        play.find("Ball").get<engine::components::Name>()->value = "Moved ball";
        play.goTo(TestPlay::k_farX);
        CHECK(play.getRoots() == Names{"Moved ball"});

        play.goTo(0.0f);
        CHECK(play.getCopy().getEntityCount() == 1);
        CHECK(play.getRoots() == Names{"Stone"});

        play.goTo(TestPlay::k_farX);
        play.goTo(0.0f);
        CHECK(play.getRoots() == Names{"Ball", "Stone"});
    }

    TEST_CASE("Played world: an object that leaves the loaded area is removed")
    {
        TestPlay play;
        play.add("Ball", 0.0f);
        play.add("Stone", 0.0f);
        play.start();

        play.find("Ball").transform().position.x = TestPlay::k_farX;
        play.goTo(0.0f);
        CHECK(play.getRoots() == Names{"Stone"});
    }

    TEST_CASE("Played world: objects that the game destroyed or added")
    {
        TestPlay play;
        const Entity town = play.addGroup("Town", 0.0f);
        play.add("A", 0.0f, town);
        play.add("B", TestPlay::k_farX, town);
        play.add("C", 0.0f);
        play.start();

        play.find("C").destroy();
        play.goTo(0.0f);
        CHECK(play.getRoots() == Names{"Town"});

        Entity own = play.getCopy().createEntity();
        own.add<engine::components::Name>({"Own"});
        play.find("Town").destroy();

        play.goTo(TestPlay::k_farX);
        CHECK(play.getRoots() == Names{"Own"});

        play.goTo(0.0f);
        CHECK(play.getRoots() == Names{"C", "Own"});
    }

    TEST_CASE("Played world: cameras and groups of several cells are always there")
    {
        TestPlay play;
        play.addGroup("Player", 0.0f).add<engine::components::Camera>({});
        const Entity town = play.addGroup("Town", 0.0f);
        play.add("A", 0.0f, town);
        play.add("B", TestPlay::k_farX, town);
        play.start();

        play.goTo(5000.0f);
        CHECK(play.getRoots() == Names{"Player", "Town"});
        CHECK(play.find("Town").getChildCount() == 0);
    }

    TEST_CASE("Played world: the game waits for near models, not for far or missing ones")
    {
        constexpr engine::assets::AssetId k_tree{1};
        constexpr engine::assets::AssetId k_tower{2};

        TestPlay play;
        play.addModel("Tree", TestPlay::k_farX, k_tree);
        play.addModel("Tower", TestPlay::k_farX + 200.0f, k_tower);
        play.start();
        CHECK_FALSE(play.isWaiting(0.0f));

        play.goTo(TestPlay::k_farX);
        CHECK(play.find("Tower").isValid());
        CHECK(play.isWaiting(TestPlay::k_farX));

        play.getWorld().setWhenMissing(engine::WhenMissing::ShowLater);
        CHECK_FALSE(play.isWaiting(TestPlay::k_farX));
        play.getWorld().setWhenMissing(engine::WhenMissing::Wait);

        play.finishModel(k_tree);
        play.update(TestPlay::k_farX);
        CHECK_FALSE(play.isWaiting(TestPlay::k_farX));
        CHECK(play.find("Tree").get<engine::components::StaticMesh>());
        CHECK(play.find("Tower").get<engine::components::MissingMesh>());

        play.update(TestPlay::k_farX + 200.0f);
        CHECK(play.isWaiting(TestPlay::k_farX + 200.0f));
        play.failModel(k_tower);
        play.update(TestPlay::k_farX + 200.0f);
        CHECK_FALSE(play.isWaiting(TestPlay::k_farX + 200.0f));
    }

    TEST_CASE("Played world: the scene knows which of its cells are there completely")
    {
        constexpr engine::assets::AssetId k_tree{1};

        TestPlay play;
        play.add("Near", 0.0f);
        play.addModel("Tree", TestPlay::k_farX, k_tree);
        play.saveWithoutFar();
        play.start();
        CHECK(play.isPresent({0, 0}));
        CHECK_FALSE(play.isPresent(TestPlay::k_far));
        REQUIRE(play.getCopy().getPresentCells().getAll().size() == 2);
        CHECK(play.getCopy().getPresentCells().getAll().at(TestPlay::k_far).bounds.has_value());
        CHECK(play.find("Near").get<engine::components::SavedObject>()->cell == CellPlace{0, 0});

        play.goTo(TestPlay::k_farX);
        CHECK(play.find("Tree").get<engine::components::SavedObject>()->cell == TestPlay::k_far);
        CHECK_FALSE(play.isPresent(TestPlay::k_far));
        CHECK_FALSE(play.isPresent({0, 0}));

        play.finishModel(k_tree);
        play.update(TestPlay::k_farX);
        CHECK(play.isPresent(TestPlay::k_far));
    }

    TEST_CASE("Played world: a damaged cell does not stop the game")
    {
        TestPlay play;
        play.add("A", 0.0f);
        play.add("B", TestPlay::k_farX);
        play.saveWithoutFar();
        std::ofstream(play.getCellFile()) << "{";
        play.start();

        play.goTo(TestPlay::k_farX);
        CHECK(play.getCopy().getEntityCount() == 0);
        CHECK_FALSE(play.isWaiting(TestPlay::k_farX));

        play.goTo(0.0f);
        CHECK(play.getRoots() == Names{"A"});
    }

    TEST_CASE("Played world: the scene and the player decide how far the world loads")
    {
        TestPlay play;
        play.add("A", 0.0f);
        play.add("B", 256.0f);
        play.add("C", 512.0f);

        play.getEdited().setWorldSettings({.loadDistance = 500.0f});
        play.start();
        CHECK(play.getRoots() == Names{"A", "B", "C"});

        play.getWorld().setDistanceShare(0.5f);
        play.goTo(0.0f);
        CHECK(play.getRoots() == Names{"A", "B"});

        play.getCopy().setWorldSettings({.loadDistance = 100.0f});
        play.goTo(0.0f);
        CHECK(play.getRoots() == Names{"A"});

        play.getCopy().setWorldSettings({.loadEverything = true});
        play.update(0.0f);
        play.goTo(0.0f);
        CHECK(play.getRoots() == Names{"A", "B", "C"});
        CHECK_FALSE(play.isWaiting(0.0f));
    }

    TEST_CASE("Played world: turning around while a cell loads or leaves loses nothing")
    {
        constexpr int k_objects = 400;
        TestPlay play;

        for(int i = 0; i < k_objects; ++i)
            play.add("Near", 0.0f);

        for(int i = 0; i < k_objects; ++i)
            play.add("Far", TestPlay::k_farX);

        play.saveWithoutFar();
        play.start();

        for(int i = 0; i < 40; ++i)
        {
            play.update(i % 3 == 0 ? 0.0f : TestPlay::k_farX);

            if(i % 5 == 0)
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }

        play.goTo(TestPlay::k_farX);
        CHECK(play.getRoots() == Names(k_objects, "Far"));
        play.goTo(0.0f);
        CHECK(play.getRoots() == Names(k_objects, "Near"));
    }
} //namespace vlx::tests

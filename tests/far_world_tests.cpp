#include "test_folder.hpp"

#include "assets/mesh_packer.hpp"
#include "far/far_cache.hpp"
#include "far/far_levels.hpp"
#include "far/far_object.hpp"
#include "far/hidden_objects.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/cell_info.hpp"
#include "engine/cell_place.hpp"
#include "engine/components/missing_mesh.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/far_world.hpp"
#include "engine/played_world.hpp"
#include "engine/scene.hpp"
#include "engine/streaming/file_streamer.hpp"
#include "engine/world_cells.hpp"

#include <doctest/doctest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using engine::CellInfo;
    using engine::CellPlace;
    using engine::CellState;
    using engine::Entity;
    using engine::FarLevels;
    using engine::FarUse;
    using engine::FarVersion;
    using engine::HiddenObjects;

    static constexpr engine::assets::AssetId k_farScene{7};
    static constexpr engine::assets::AssetId k_house{8};
    static constexpr float k_pixelPerMetre = 0.00107f;
    static constexpr uint32_t k_finestTriangles = 10;

    static engine::assets::PackedMesh makeLevels()
    {
        constexpr uint32_t k_corners = 3 * k_finestTriangles;

        engine::assets::MeshData mesh;
        mesh.groups.resize(FarLevels::k_count);

        for(uint32_t i = 0; i < k_corners; ++i)
        {
            mesh.vertices.push_back({math::Vec3(i, i % 3, 0.0f), math::Vec3(0.0f, 1.0f, 0.0f), math::Vec2(i, 0.0f)});
            mesh.indices.push_back(i);
        }

        engine::assets::MeshPart& part = mesh.parts.emplace_back();
        part.indexCount = k_corners;
        part.materialIndex = 0;
        part.groups = {0, 1};
        mesh.groups.front().indexCount = k_corners;

        for(uint32_t level = 1; level < FarLevels::k_count; ++level)
        {
            const uint32_t count = k_corners - 6 * level;
            part.levels.push_back({static_cast<uint32_t>(mesh.indices.size()), count, FarVersion::k_error * static_cast<float>(1u << level), {level, 1}});
            mesh.groups[level].indexCount = count;

            for(uint32_t i = 0; i < count; ++i)
                mesh.indices.push_back(k_corners - 1 - i);
        }

        return engine::assets::MeshPacker(mesh).pack();
    }

    static std::vector<float> readPositions(const engine::assets::PackedMesh& mesh, uint32_t offset, uint32_t count)
    {
        std::vector<float> positions;

        for(uint32_t i = 0; i < count; ++i)
            positions.push_back(engine::assets::MeshPacker::unpackVertex(mesh, engine::assets::MeshPacker::unpackIndex(mesh, offset + i)).position.x);

        return positions;
    }

    class ShownFarWorld
    {
    public:
        static constexpr CellPlace k_near{0, 0};
        static constexpr CellPlace k_far{8, 0};
        static constexpr float k_farX = 1024.0f;

        ShownFarWorld() : m_far(m_streamer, m_assets, {[this](const std::vector<engine::FarMaterial>& materials) { return m_hasMaterials ? std::optional(std::vector<engine::MaterialId>(materials.size())) : std::nullopt; }, [this] { return m_freeMemory; }})
        {

        }

        void addCell(const CellPlace& place, bool isMade = true)
        {
            const math::Vec2 corner = place.getCorner();
            m_cells[place].bounds = {math::Vec3(corner.x, 0.0f, corner.y), math::Vec3(corner.x + CellPlace::k_size, 10.0f, corner.y + CellPlace::k_size)};

            if(isMade)
                make(place);
        }

        void make(const CellPlace& place)
        {
            FarVersion version;
            version.mesh = makeLevels();
            version.materials.push_back({{}, "Default", {}});
            REQUIRE(engine::FarCache(m_folder.getPath(), k_farScene).save(place, 1, version));
        }

        void open()
        {
            m_far.open(m_folder.getPath(), k_farScene, m_cells);
        }

        void look(float x, float farthest = 2000.0f)
        {
            m_far.setView({{x, 0.0f, 0.0f}, k_pixelPerMetre, 0.0f, farthest});
            finish();
        }

        void update()
        {
            m_far.update();

            while(const std::optional<engine::FarWorld::Finished> finished = m_far.takeFinished())
            {
                m_triangles[finished->place] = finished->mesh.parts.front().indexCount / 3;
                ++m_madeCount;
                m_far.complete(*finished, engine::Mesh{});
            }
        }

        void finish()
        {
            update();

            while(m_far.isBusy())
            {
                std::this_thread::yield();
                update();
            }
        }

        uint32_t getLevel(const CellPlace& place) const
        {
            return (k_finestTriangles - m_triangles.at(place)) / 2;
        }

        uint32_t getVisibleCount()
        {
            uint32_t count = 0;

            m_far.getMeshes().each([&](engine::PlacedId, const engine::PlacedMesh& mesh)
            {
                CHECK(m_assets.get(mesh.mesh) != nullptr);
                count += mesh.isVisible;
            });

            return count;
        }

        engine::FarWorld& getFar() { return m_far; }
        engine::AssetStore& getAssets() { return m_assets; }
        engine::FileStreamer& getStreamer() { return m_streamer; }
        const std::filesystem::path& getPath() const { return m_folder.getPath(); }
        int getMadeCount() const { return m_madeCount; }
        void setFreeMemory(int64_t bytes) { m_freeMemory = bytes; }
        void setHasMaterials(bool hasMaterials) { m_hasMaterials = hasMaterials; }

    private:
        TestFolder m_folder;
        engine::AssetStore m_assets;
        engine::FileStreamer m_streamer{2};
        std::map<CellPlace, CellInfo> m_cells;
        std::map<CellPlace, uint32_t> m_triangles;
        int m_madeCount{0};
        int64_t m_freeMemory{1024 * 1024 * 1024};
        bool m_hasMaterials{true};
        engine::FarWorld m_far;
    };

    TEST_CASE("A far cell needs a coarser level the farther away it is")
    {
        const auto choose = [](float distance) { return FarLevels::choose(k_pixelPerMetre * distance); };

        CHECK(choose(0.0f) == 0);
        CHECK(choose(300.0f) == 0);
        CHECK(choose(320.0f) == 1);
        CHECK(choose(640.0f) == 2);
        CHECK(choose(1300.0f) == 3);
        CHECK(choose(2600.0f) == 4);
        CHECK(choose(100'000.0f) == FarLevels::k_count - 1);
    }

    TEST_CASE("Removing the finer levels of a far version keeps the coarser ones as they are")
    {
        const engine::assets::PackedMesh full = makeLevels();
        const engine::assets::MeshPart& fullPart = full.parts.front();

        engine::assets::PackedMesh same = full;
        FarLevels::removeFiner(same, 0);
        CHECK(same.vertices.size() == full.vertices.size());
        CHECK(same.parts.front().levels.size() == fullPart.levels.size());

        engine::assets::PackedMesh coarse = full;
        FarLevels::removeFiner(coarse, 2);
        const engine::assets::MeshPart& part = coarse.parts.front();

        REQUIRE(part.levels.size() == 2);
        CHECK(part.indexCount == fullPart.levels[1].indexCount);
        CHECK(part.levels[0].error == fullPart.levels[2].error);
        CHECK(coarse.vertices.size() == part.indexCount);
        CHECK(coarse.groups.size() == 3);
        CHECK(coarse.groups[part.groups.first].indexCount == part.indexCount);
        CHECK(coarse.groups[part.levels[1].groups.first].indexCount == part.levels[1].indexCount);
        CHECK(readPositions(coarse, part.indexOffset, part.indexCount) == readPositions(full, fullPart.levels[1].indexOffset, fullPart.levels[1].indexCount));
        CHECK(readPositions(coarse, part.levels[1].indexOffset, part.levels[1].indexCount) == readPositions(full, fullPart.levels[3].indexOffset, fullPart.levels[3].indexCount));
    }

    TEST_CASE("Far world: cells around the viewer are shown, each in the detail that it needs")
    {
        ShownFarWorld world;

        for(int32_t x = 0; x <= 40; x += 4)
            world.addCell({x, 0});

        world.open();
        world.update();
        CHECK(world.getMadeCount() == 0);
        CHECK(world.getFar().isReady(ShownFarWorld::k_near));

        world.look(0.0f);
        CHECK(world.getVisibleCount() == 5);
        CHECK(world.getLevel({0, 0}) == 0);
        CHECK(world.getLevel({4, 0}) == 1);
        CHECK(world.getLevel({8, 0}) == 2);
        CHECK(world.getLevel({16, 0}) == 3);
        CHECK(world.getFar().isReady({40, 0}));
        CHECK_FALSE(world.getFar().isShown({40, 0}));

        world.look(5120.0f);
        CHECK(world.getFar().isShown({40, 0}));
        CHECK_FALSE(world.getFar().isShown(ShownFarWorld::k_near));
        CHECK(world.getAssets().getMeshCount() == world.getFar().getMeshes().getCount());
    }

    TEST_CASE("Far world: a cell gets finer at once and coarser only when it is much too fine")
    {
        ShownFarWorld world;
        world.addCell(ShownFarWorld::k_near);
        world.open();

        world.look(700.0f);
        CHECK(world.getLevel(ShownFarWorld::k_near) == 2);

        world.look(400.0f);
        CHECK(world.getLevel(ShownFarWorld::k_near) == 1);

        world.look(700.0f);
        CHECK(world.getLevel(ShownFarWorld::k_near) == 1);

        world.look(1500.0f);
        CHECK(world.getLevel(ShownFarWorld::k_near) == 3);
        CHECK(world.getMadeCount() == 3);
        CHECK(world.getAssets().getMeshCount() == 1);
    }

    TEST_CASE("Far world: a lower detail setting frees the finer levels at once")
    {
        ShownFarWorld world;
        world.addCell(ShownFarWorld::k_near);
        world.addCell(ShownFarWorld::k_far);
        world.open();

        world.look(400.0f);
        CHECK(world.getLevel(ShownFarWorld::k_near) == 1);
        world.getFar().reloadTooFine();
        world.look(400.0f);
        CHECK(world.getMadeCount() == 2);

        world.getFar().setView({{400.0f, 0.0f, 0.0f}, k_pixelPerMetre * 2.0f, 0.0f, 2000.0f});
        world.getFar().reloadTooFine();
        CHECK(world.getVisibleCount() == 2);
        world.finish();

        CHECK(world.getLevel(ShownFarWorld::k_near) == 2);
        CHECK(world.getLevel(ShownFarWorld::k_far) == 2);
        CHECK(world.getMadeCount() == 4);
        CHECK(world.getAssets().getMeshCount() == 2);
    }

    TEST_CASE("Far world: with little memory only the coarsest level loads")
    {
        ShownFarWorld world;
        world.addCell(ShownFarWorld::k_near);
        world.open();
        world.setFreeMemory(0);

        world.look(200.0f);
        CHECK(world.getLevel(ShownFarWorld::k_near) == FarLevels::k_count - 1);
        CHECK(world.getMadeCount() == 1);

        world.setFreeMemory(1024 * 1024 * 1024);
        world.look(200.0f);
        CHECK(world.getLevel(ShownFarWorld::k_near) == 0);
    }

    TEST_CASE("Far world: a cell with its real objects needs no far version until they leave")
    {
        ShownFarWorld world;
        world.addCell(ShownFarWorld::k_near);
        world.open();
        world.getFar().use(ShownFarWorld::k_near, FarUse::Unused);

        world.look(300.0f);
        CHECK(world.getMadeCount() == 0);
        CHECK_FALSE(world.getFar().isReady(ShownFarWorld::k_near));

        world.getFar().use(ShownFarWorld::k_near, FarUse::Prepared);
        world.look(300.0f);
        CHECK(world.getFar().isReady(ShownFarWorld::k_near));
        CHECK_FALSE(world.getFar().isShown(ShownFarWorld::k_near));
        CHECK(world.getVisibleCount() == 0);

        world.getFar().use(ShownFarWorld::k_near, FarUse::Shown);
        CHECK(world.getFar().isShown(ShownFarWorld::k_near));
        CHECK(world.getVisibleCount() == 1);
        CHECK(world.getMadeCount() == 1);
    }

    TEST_CASE("Far world: a missing far version holds nothing up and appears as soon as it is made")
    {
        ShownFarWorld world;
        world.addCell(ShownFarWorld::k_near, false);
        world.open();

        world.look(300.0f);
        CHECK(world.getFar().isReady(ShownFarWorld::k_near));
        CHECK(world.getFar().isMissing(ShownFarWorld::k_near));
        CHECK(world.getVisibleCount() == 0);

        world.make(ShownFarWorld::k_near);
        world.look(300.0f);
        CHECK(world.getVisibleCount() == 0);

        world.getFar().reload(ShownFarWorld::k_near);
        world.look(300.0f);
        CHECK(world.getVisibleCount() == 1);
        CHECK_FALSE(world.getFar().isMissing(ShownFarWorld::k_near));

        world.getFar().reload(ShownFarWorld::k_near);
        world.look(300.0f);
        CHECK(world.getVisibleCount() == 1);
        CHECK(world.getMadeCount() == 2);
        CHECK(world.getAssets().getMeshCount() == 1);
    }

    TEST_CASE("Far world: it is complete when everything that can be seen is loaded")
    {
        ShownFarWorld world;
        CHECK(world.getFar().isComplete());

        world.addCell(ShownFarWorld::k_near);
        world.addCell(ShownFarWorld::k_far, false);
        world.addCell({40, 0});
        world.open();
        CHECK(world.getFar().isUsed());
        CHECK_FALSE(world.getFar().isComplete());

        world.getFar().setView({{200.0f, 0.0f, 0.0f}, k_pixelPerMetre, 0.0f, 2000.0f});
        CHECK_FALSE(world.getFar().isComplete());

        world.look(200.0f);
        CHECK(world.getFar().isComplete());

        world.setFreeMemory(0);
        world.look(5120.0f);
        CHECK(world.getLevel({40, 0}) == FarLevels::k_count - 1);
        CHECK(world.getFar().isComplete());

        world.setFreeMemory(1024 * 1024 * 1024);
        CHECK_FALSE(world.getFar().isComplete());
        world.look(5120.0f);
        CHECK(world.getFar().isComplete());

        world.getFar().reload({40, 0});
        CHECK_FALSE(world.getFar().isComplete());

        world.getFar().useNone();
        CHECK(world.getFar().isComplete());
        CHECK_FALSE(world.getFar().isUsed());
    }

    TEST_CASE("Far world: a finished game reads the far versions out of one big file")
    {
        ShownFarWorld world;
        world.make(ShownFarWorld::k_near);

        const std::filesystem::path source = engine::FarCache(world.getPath(), k_farScene).getFile(ShownFarWorld::k_near);
        std::ifstream stream(source, std::ios::binary);
        const std::string bytes{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
        const std::string start = "other things";
        const std::filesystem::path file = world.getPath() / "Game.vlxpack";
        std::ofstream(file, std::ios::binary) << start << bytes << std::string(bytes.size(), 'x');

        world.getFar().open({{ShownFarWorld::k_near, {}, {file, start.size(), bytes.size()}}, {ShownFarWorld::k_far, {}, {file, start.size() + bytes.size(), bytes.size()}}});
        world.look(300.0f);

        CHECK(world.getFar().isShown(ShownFarWorld::k_near));
        CHECK_FALSE(world.getFar().isShown(ShownFarWorld::k_far));
        CHECK(world.getFar().isComplete());
        CHECK(std::filesystem::exists(file));

        world.getFar().close();
        CHECK(world.getVisibleCount() == 0);
        CHECK(world.getAssets().getMeshCount() == 0);
    }

    TEST_CASE("Far world: a mesh that was on its way when the world closed is thrown away")
    {
        ShownFarWorld world;
        world.addCell(ShownFarWorld::k_near);
        world.open();
        world.getFar().setView({{300.0f, 0.0f, 0.0f}, k_pixelPerMetre, 0.0f, 2000.0f});
        std::optional<engine::FarWorld::Finished> finished;

        while(!finished)
        {
            world.getFar().update();
            finished = world.getFar().takeFinished();
        }

        world.getFar().close();
        world.open();
        world.getFar().complete(*finished, engine::Mesh{});
        CHECK(world.getAssets().getMeshCount() == 0);

        world.finish();
        CHECK(world.getVisibleCount() == 1);

        CHECK_FALSE(world.getFar().isMissing(ShownFarWorld::k_near));

        world.getFar().setEnabled(false);
        CHECK(world.getVisibleCount() == 0);
        CHECK(world.getAssets().getMeshCount() == 0);
        CHECK(world.getFar().isReady(ShownFarWorld::k_near));
        CHECK(world.getFar().isMissing(ShownFarWorld::k_near));
    }

    class SwappedWorld
    {
    public:
        static constexpr CellPlace k_near{0, 0};
        static constexpr CellPlace k_far{8, 0};
        static constexpr float k_farX = 1024.0f;
        static constexpr size_t k_houses = 20;

        SwappedWorld() : m_houseMesh(addHouseMesh(m_world.getAssets())), m_edited("Main"), m_cells(m_world.getStreamer(), m_world.getAssets(), m_database, makeMeshes()), m_played(m_world.getStreamer(), {[this](engine::Primitive) { return m_houseMesh; }, [this](std::span<const Entity> entities) { loadFor(entities); }, [this](Entity entity) { return isLoadingFor(entity); }, &m_world.getFar()})
        {
            m_cells.setScene(&m_edited);

            for(size_t i = 0; i < k_houses; ++i)
            {
                addHouse(static_cast<float>(i));
                addHouse(k_farX + static_cast<float>(i));
            }

            REQUIRE(m_cells.save(m_world.getPath() / "world.vlxscene"));
            m_world.addCell(k_near);
            m_world.addCell(k_far);
            m_world.open();
            updateCells(0.0f);
        }

        void updateCells(float x)
        {
            m_world.getFar().setView({{x, 0.0f, 0.0f}, k_pixelPerMetre, 0.0f, 2000.0f});
            m_cells.update();
            m_world.update();
        }

        void finishCells()
        {
            updateCells(0.0f);

            while(m_cells.isBusy() || m_world.getFar().isBusy())
                updateCells(0.0f);

            updateCells(0.0f);
        }

        void play(float x)
        {
            std::vector<engine::PlayedCell> cells = m_cells.findPlayedCells();
            m_copy = m_edited.clone();
            m_played.start(*m_copy, std::move(cells), {x, 0.0f, 0.0f});
        }

        void updatePlay(float x)
        {
            m_world.getFar().setView({{x, 0.0f, 0.0f}, k_pixelPerMetre, 0.0f, 2000.0f});
            m_played.update({x, 0.0f, 0.0f});
            m_world.update();
        }

        void finishPlay(float x)
        {
            updatePlay(x);

            while(m_played.isBusy() || m_world.getFar().isBusy())
                updatePlay(x);

            updatePlay(x);
        }

        size_t countVisible(engine::Scene& scene, const CellPlace& place)
        {
            size_t count = 0;

            scene.eachEntity([&](Entity entity)
            {
                if(!HiddenObjects::isHidden(entity) && CellPlace::find(entity.getWorldPosition()) == place)
                    ++count;
            });

            return count;
        }

        void setModelLoaded(bool isLoaded) { m_isLoaded = isLoaded; }
        engine::FarWorld& getFar() { return m_world.getFar(); }
        engine::WorldCells& getCells() { return m_cells; }
        engine::PlayedWorld& getPlayed() { return m_played; }
        engine::Scene& getEdited() { return m_edited; }
        engine::Scene& getCopy() { return *m_copy; }

    private:
        static engine::MeshId addHouseMesh(engine::AssetStore& assets)
        {
            engine::Mesh mesh;
            mesh.name = "House";
            mesh.source = k_house;
            return assets.add(std::move(mesh));
        }

        engine::SceneMeshes makeMeshes()
        {
            engine::SceneMeshes meshes;
            meshes.loadPrimitive = [this](engine::Primitive) { return m_houseMesh; };
            meshes.loadModels = [](std::span<const engine::assets::AssetId>) {};
            meshes.cancelLoading = [] {};
            meshes.loadFor = [this](std::span<const Entity> entities) { loadFor(entities); };
            meshes.isLoadingFor = [this](Entity entity) { return isLoadingFor(entity); };
            meshes.farWorld = &m_world.getFar();
            return meshes;
        }

        void addHouse(float x)
        {
            Entity entity = m_edited.createEntity();
            entity.transform().position = {x, 0.0f, 0.0f};
            entity.add<engine::components::MissingMesh>({k_house, "House", ""});
        }

        void loadFor(std::span<const Entity> entities)
        {
            for(Entity entity : entities)
            {
                if(!m_isLoaded || !entity.get<engine::components::MissingMesh>())
                    continue;

                entity.remove<engine::components::MissingMesh>();
                entity.add<engine::components::StaticMesh>({m_houseMesh});
            }
        }

        bool isLoadingFor(Entity entity) const
        {
            return !m_isLoaded && entity.get<engine::components::MissingMesh>();
        }

        ShownFarWorld m_world;
        engine::assets::AssetDatabase m_database;
        engine::MeshId m_houseMesh;
        engine::Scene m_edited;
        engine::WorldCells m_cells;
        std::unique_ptr<engine::Scene> m_copy;
        engine::PlayedWorld m_played;
        bool m_isLoaded{true};
    };

    TEST_CASE("Editor: a far version and the real objects change places in one frame")
    {
        SwappedWorld world;
        CHECK_FALSE(world.getFar().isShown(SwappedWorld::k_far));
        CHECK(world.countVisible(world.getEdited(), SwappedWorld::k_far) == SwappedWorld::k_houses);

        const auto checkOne = [&]
        {
            const size_t visible = world.countVisible(world.getEdited(), SwappedWorld::k_far);
            CHECK(visible == (world.getFar().isShown(SwappedWorld::k_far) ? 0 : SwappedWorld::k_houses));
        };

        world.getCells().unload({&SwappedWorld::k_far, 1});

        while(world.getCells().isBusy())
        {
            world.updateCells(0.0f);
            checkOne();
        }

        CHECK(world.getFar().isShown(SwappedWorld::k_far));
        CHECK_FALSE(world.getEdited().getPresentCells().isComplete(SwappedWorld::k_far));

        world.setModelLoaded(false);
        world.getCells().load({&SwappedWorld::k_far, 1});

        for(int frame = 0; frame < 2000 && world.getCells().getState(SwappedWorld::k_far) != CellState::Loaded; ++frame)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            world.updateCells(0.0f);
            checkOne();
        }

        world.updateCells(0.0f);
        CHECK(world.getCells().getState(SwappedWorld::k_far) == CellState::Loaded);
        CHECK(world.getEdited().getEntityCount() == 2 * SwappedWorld::k_houses);
        CHECK(world.getFar().isShown(SwappedWorld::k_far));
        checkOne();
        CHECK_FALSE(world.getEdited().getPresentCells().isComplete(SwappedWorld::k_far));

        world.setModelLoaded(true);
        world.updateCells(0.0f);
        CHECK(world.getEdited().getPresentCells().isComplete(SwappedWorld::k_far));
        CHECK_FALSE(world.getFar().isShown(SwappedWorld::k_far));
        checkOne();
        CHECK_FALSE(world.getCells().isModified());
    }

    TEST_CASE("Editor: saving while the objects of a cell still wait shows them")
    {
        SwappedWorld world;
        world.getCells().unload({&SwappedWorld::k_far, 1});
        world.finishCells();
        world.setModelLoaded(false);
        world.getCells().load({&SwappedWorld::k_far, 1});
        world.getCells().finish();
        CHECK(world.countVisible(world.getEdited(), SwappedWorld::k_far) == 0);

        const TestFolder folder;
        REQUIRE(world.getCells().save(folder.getPath() / "world.vlxscene"));
        CHECK(world.countVisible(world.getEdited(), SwappedWorld::k_far) == SwappedWorld::k_houses);
    }

    TEST_CASE("Played world: the far version stays until all objects and their meshes are there")
    {
        SwappedWorld world;
        world.getCells().unload({&SwappedWorld::k_far, 1});
        world.finishCells();
        world.play(0.0f);
        world.finishPlay(0.0f);
        CHECK(world.getFar().isShown(SwappedWorld::k_far));
        CHECK_FALSE(world.getFar().isShown(SwappedWorld::k_near));
        CHECK(world.countVisible(world.getCopy(), SwappedWorld::k_near) == SwappedWorld::k_houses);

        world.setModelLoaded(false);
        world.finishPlay(SwappedWorld::k_farX - 200.0f);
        CHECK(world.getCopy().getEntityCount() == SwappedWorld::k_houses);
        CHECK(world.countVisible(world.getCopy(), SwappedWorld::k_far) == 0);
        CHECK(world.getFar().isShown(SwappedWorld::k_far));
        CHECK(world.getFar().isShown(SwappedWorld::k_near));

        world.setModelLoaded(true);
        world.updatePlay(SwappedWorld::k_farX - 200.0f);
        CHECK(world.countVisible(world.getCopy(), SwappedWorld::k_far) == SwappedWorld::k_houses);
        CHECK_FALSE(world.getFar().isShown(SwappedWorld::k_far));
    }

    TEST_CASE("Played world: objects leave only after their far version is there")
    {
        SwappedWorld world;
        world.play(0.0f);
        world.finishPlay(0.0f);
        CHECK_FALSE(world.getFar().isReady(SwappedWorld::k_near));

        for(int frame = 0; frame < 2000 && !world.getFar().isShown(SwappedWorld::k_near); ++frame)
        {
            CHECK(world.countVisible(world.getCopy(), SwappedWorld::k_near) == SwappedWorld::k_houses);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            world.updatePlay(SwappedWorld::k_farX / 2.0f);
        }

        world.finishPlay(SwappedWorld::k_farX / 2.0f);
        CHECK(world.getFar().isShown(SwappedWorld::k_near));
        CHECK(world.getCopy().getEntityCount() == 0);
    }
} //namespace vlx::tests

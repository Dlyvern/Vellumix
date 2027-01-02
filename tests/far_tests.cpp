#include "test_folder.hpp"
#include "test_model.hpp"

#include "assets/mesh_optimizer.hpp"
#include "assets/mesh_packer.hpp"
#include "assets/model_cache.hpp"
#include "far/far_cache.hpp"
#include "far/far_maker.hpp"
#include "far/far_meshes.hpp"
#include "far/far_scene.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/components/light.hpp"
#include "engine/components/missing_mesh.hpp"
#include "engine/components/own_materials.hpp"
#include "engine/components/physics.hpp"
#include "engine/components/scripts.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/far_versions.hpp"
#include "engine/primitives.hpp"
#include "engine/scene.hpp"
#include "engine/streaming/file_streamer.hpp"
#include "engine/world_cells.hpp"

#include "vellumix/core/thread_pool.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using engine::CellPlace;
    using engine::Entity;
    using engine::FarCache;
    using engine::FarMaker;
    using engine::FarMaterial;
    using engine::FarMeshes;
    using engine::FarObject;
    using engine::FarVersion;
    using engine::FarVersions;
    using engine::Primitive;

    static constexpr engine::assets::AssetId k_model{1};
    static constexpr engine::assets::AssetId k_paint{2};
    static constexpr CellPlace k_middle{0, 0};
    static const std::atomic<bool> k_goesOn{false};

    static engine::assets::ModelData makeModelData(engine::assets::MeshData mesh, bool hasLevels = false)
    {
        mesh.name = "Mesh";

        engine::assets::MeshPacker packer(mesh);
        packer.snapPositions();

        if(hasLevels)
            engine::assets::MeshOptimizer(mesh).addLevels();

        engine::assets::ModelData model;
        model.packedMeshes.push_back(packer.pack());
        model.materialsData.resize(2);
        model.materialsData[0].name = "Stone";
        model.materialsData[1].name = "Grass";
        return model;
    }

    static FarObject makeObject(const math::Vec3& position, float scale = 1.0f)
    {
        FarObject object;
        object.model = k_model;
        object.mesh = "Mesh";
        object.matrix = math::scale(math::translate(math::identity(), position), math::Vec3(scale));
        return object;
    }

    static FarObject makeCube(const math::Vec3& position, const math::Vec3& scale = math::Vec3(1.0f))
    {
        FarObject object;
        object.primitive = Primitive::Cube;
        object.matrix = math::scale(math::translate(math::identity(), position), scale);
        return object;
    }

    static FarVersion make(const FarMeshes& meshes, const std::vector<FarObject>& objects, const std::vector<FarObject>& neighbours = {})
    {
        std::optional<FarVersion> version = FarMaker(meshes).make(k_middle, objects, neighbours, k_goesOn);
        REQUIRE(version);
        return std::move(*version);
    }

    static std::vector<engine::assets::MeshVertex> readCorners(const FarVersion& version, size_t part)
    {
        std::vector<engine::assets::MeshVertex> corners;
        const engine::assets::MeshPart& source = version.mesh.parts[part];

        for(uint32_t i = 0; i < source.indexCount; ++i)
            corners.push_back(engine::assets::MeshPacker::unpackVertex(version.mesh, engine::assets::MeshPacker::unpackIndex(version.mesh, source.indexOffset + i)));

        return corners;
    }

    static float findWorstNormal(const FarVersion& version)
    {
        float worst = 1.0f;

        for(size_t part = 0; part < version.mesh.parts.size(); ++part)
        {
            const std::vector<engine::assets::MeshVertex> corners = readCorners(version, part);

            for(size_t i = 0; i < corners.size(); i += 3)
            {
                const math::Vec3 facing = math::normalize(math::cross(corners[i + 1].position - corners[i].position, corners[i + 2].position - corners[i].position));

                for(size_t k = i; k < i + 3; ++k)
                    worst = std::min(worst, math::dot(facing, corners[k].normal));
            }
        }

        return worst;
    }

    static engine::assets::MeshData makeGround(float firstX, uint32_t material)
    {
        constexpr uint32_t k_steps = 32;
        constexpr float k_size = 16.0f;

        engine::assets::MeshData mesh;

        for(uint32_t z = 0; z <= k_steps; ++z)
        {
            for(uint32_t x = 0; x <= k_steps; ++x)
            {
                const math::Vec2 place = math::Vec2(x, z) * (k_size / k_steps);
                const float height = z % 2 == 0 ? 0.0f : 0.0625f;
                mesh.vertices.push_back({{firstX + place.x, height, place.y}, {0.0f, 1.0f, 0.0f}, place});
            }
        }

        for(uint32_t z = 0; z < k_steps; ++z)
        {
            for(uint32_t x = 0; x < k_steps; ++x)
            {
                const uint32_t corner = z * (k_steps + 1) + x;
                mesh.indices.insert(mesh.indices.end(), {corner, corner + k_steps + 1, corner + 1, corner + 1, corner + k_steps + 1, corner + k_steps + 2});
            }
        }

        engine::assets::MeshPart& part = mesh.parts.emplace_back();
        part.indexCount = static_cast<uint32_t>(mesh.indices.size());
        part.materialIndex = material;
        return mesh;
    }

    static std::set<float> findBorder(const FarVersion& version, size_t part, float x)
    {
        std::set<float> border;

        for(const engine::assets::MeshVertex& corner : readCorners(version, part))
        {
            if(std::abs(corner.position.x - x) < 0.001f)
                border.insert(std::round(corner.position.z * 100.0f));
        }

        return border;
    }

    class FarWorld
    {
    public:
        static constexpr CellPlace k_near{0, 0};
        static constexpr CellPlace k_far{8, 0};
        static constexpr float k_farX = 1024.0f;

        FarWorld() : m_cube(addCube(m_assets)), m_scene("Main"), m_cells(m_streamer, m_assets, m_database, {[this](Primitive) { return m_cube; }, [](std::span<const engine::assets::AssetId>) {}, [] {}, [](std::span<const engine::Entity>) {}, [](engine::Entity) { return false; }}), m_versions(m_threadPool)
        {
            m_cells.setScene(&m_scene);
        }

        Entity add(float x)
        {
            Entity entity = m_scene.createEntity();
            entity.transform().position = {x, 0.0f, 0.0f};
            entity.add<engine::components::StaticMesh>({m_cube});
            return entity;
        }

        size_t make()
        {
            const std::filesystem::path scene = m_folder.getPath() / "main.vlxscene";
            REQUIRE(m_cells.save(scene));
            m_versions.start({scene, k_scene, m_folder.getPath(), m_models});
            m_versions.finish();
            CHECK_FALSE(m_versions.isBusy());
            CHECK(m_versions.getProgress().madeCount == m_versions.getProgress().count);
            return m_versions.getProgress().madeCount;
        }

        std::optional<FarVersion> load(const CellPlace& place) const
        {
            return getCache().load(place);
        }

        FarCache getCache() const
        {
            return {m_folder.getPath(), k_scene};
        }

        void addModel(const std::string& text)
        {
            m_models[k_model] = m_folder.write("model.fbx", text);
        }

        engine::Scene& getScene()
        {
            return m_scene;
        }

        const std::filesystem::path& getPath() const
        {
            return m_folder.getPath();
        }

    private:
        static constexpr engine::assets::AssetId k_scene{3};

        static engine::MeshId addCube(engine::AssetStore& assets)
        {
            engine::Mesh mesh;
            mesh.primitive = Primitive::Cube;
            mesh.bounds = {math::Vec3(-0.5f), math::Vec3(0.5f)};
            return assets.add(std::move(mesh));
        }

        TestFolder m_folder;
        core::ThreadPool m_threadPool{2};
        engine::AssetStore m_assets;
        engine::assets::AssetDatabase m_database;
        engine::FileStreamer m_streamer{2};
        engine::MeshId m_cube;
        engine::Scene m_scene;
        engine::WorldCells m_cells;
        std::unordered_map<engine::assets::AssetId, std::filesystem::path> m_models;
        FarVersions m_versions;
    };

    TEST_CASE("A far version joins all objects with the same material")
    {
        FarMeshes meshes;
        meshes.addPrimitive(Primitive::Cube, 1.0f);

        FarObject painted = makeCube({8.0f, 0.0f, 0.0f});
        painted.ownMaterials.emplace(engine::Primitives::k_material, k_paint);

        const FarVersion version = make(meshes, {makeCube({0.0f, 0.0f, 0.0f}), makeCube({4.0f, 0.0f, 0.0f}), painted});
        REQUIRE(version.mesh.parts.size() == 2);
        CHECK(version.materials == std::vector<FarMaterial>{{{}, "Default", {}}, {{}, "Default", k_paint}});
        CHECK(version.mesh.parts[0].materialIndex == 0);
        CHECK(version.mesh.parts[0].indexCount == 72);
        CHECK(version.mesh.parts[1].materialIndex == 1);
        CHECK(version.mesh.parts[1].indexCount == 36);

        const math::Vec3 origin = FarMaker::getOrigin(k_middle);
        CHECK(version.mesh.bounds.min.x + origin.x == doctest::Approx(-0.5f));
        CHECK(version.mesh.bounds.max.x + origin.x == doctest::Approx(8.5f));
        CHECK(version.mesh.bounds.max.y == doctest::Approx(0.5f));
    }

    TEST_CASE("Mirrored and stretched objects look outwards in the far version")
    {
        FarMeshes meshes;
        meshes.addPrimitive(Primitive::Cube, 2.0f);
        meshes.addPrimitive(Primitive::Cube, 20.0f);

        const FarVersion version = make(meshes, {makeCube({0.0f, 0.0f, 0.0f}, {-2.0f, 1.0f, 1.0f}), makeCube({8.0f, 0.0f, 0.0f}, {1.0f, 20.0f, 3.0f})});
        CHECK(version.mesh.parts[0].indexCount == 72);
        CHECK(findWorstNormal(version) > 0.99f);
    }

    TEST_CASE("Small, flat and unknown objects are not in the far version")
    {
        FarMeshes meshes;
        meshes.addPrimitive(Primitive::Cube, 0.1f);
        meshes.addPrimitive(Primitive::Cube, 1.0f);

        CHECK(make(meshes, {}).isEmpty());
        CHECK(make(meshes, {makeCube({0.0f, 0.0f, 0.0f}, math::Vec3(0.1f))}).isEmpty());
        CHECK(make(meshes, {makeCube({0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 1.0f})}).isEmpty());
        CHECK(make(meshes, {makeObject({0.0f, 0.0f, 0.0f})}).isEmpty());
    }

    TEST_CASE("A far version starts with a coarse level of a mesh and gets coarser levels itself")
    {
        const engine::assets::ModelData model = makeModelData(engine::Primitives::sphere(1.0f, 128, 64), true);
        FarMeshes meshes;
        meshes.addModel(k_model, model, {{"Mesh", {1.0f, 40.0f}}});

        const auto countCorners = [&](float scale)
        {
            const std::vector<FarMeshes::MaterialSurface> surfaces = meshes.findSurfaces(makeObject({0.0f, 0.0f, 0.0f}, scale));
            REQUIRE(surfaces.size() == 1);
            CHECK(surfaces.front().material == "Stone");
            return surfaces.front().surface->indices.size();
        };

        CHECK(countCorners(1.0f) < countCorners(40.0f));
        CHECK(countCorners(40.0f) <= model.packedMeshes.front().parts.front().indexCount);

        const FarVersion version = make(meshes, {makeObject({0.0f, 0.0f, 0.0f}, 40.0f)});
        REQUIRE(version.mesh.parts.size() == 1);

        const engine::assets::MeshPart& part = version.mesh.parts.front();
        REQUIRE(part.levels.size() >= 2);
        CHECK(part.indexCount > part.levels[0].indexCount);
        CHECK(part.levels[0].indexCount > part.levels[1].indexCount);
        CHECK(part.levels[0].error > FarVersion::k_error);
        CHECK(part.levels[1].error > part.levels[0].error);
        CHECK(part.groups.count > 0);
        CHECK(part.textureDensity > 0.0f);

        for(const engine::assets::MeshVertex& corner : readCorners(version, 0))
            CHECK(std::abs(math::length(corner.position + FarMaker::getOrigin(k_middle)) - 40.0f) < 0.1f);
    }

    TEST_CASE("Loose pieces like leaves get fewer before the objects are joined, solid surfaces keep their border")
    {
        constexpr uint32_t k_leaves = 64;
        constexpr uint32_t k_steps = 4;
        constexpr float k_width = 0.25f;

        engine::assets::MeshData leaves;

        for(uint32_t i = 0; i < k_leaves; ++i)
        {
            const auto first = static_cast<uint32_t>(leaves.vertices.size());

            for(uint32_t corner = 0; corner < (k_steps + 1) * 2; ++corner)
            {
                const math::Vec2 place = math::Vec2(corner % 2, corner / 2) * k_width;
                leaves.vertices.push_back({{static_cast<float>(i) + place.x, 2.0f, place.y}, {0.0f, 1.0f, 0.0f}, place});
            }

            for(uint32_t step = first; step < first + k_steps * 2; step += 2)
                leaves.indices.insert(leaves.indices.end(), {step, step + 2, step + 1, step + 1, step + 2, step + 3});
        }

        leaves.parts.push_back({.indexOffset = 0, .indexCount = static_cast<uint32_t>(leaves.indices.size()), .materialIndex = 0});

        engine::assets::ModelData model = makeModelData(leaves);
        model.packedMeshes.push_back(makeModelData(makeGround(0.0f, 1)).packedMeshes.front());
        model.packedMeshes.back().name = "Ground";

        FarMeshes meshes;
        meshes.addModel(k_model, model, {{"Mesh", {1.0f}}, {"Ground", {1.0f}}});

        const auto countCorners = [&](const std::string& mesh)
        {
            FarObject object = makeObject({0.0f, 0.0f, 0.0f});
            object.mesh = mesh;
            const std::vector<FarMeshes::MaterialSurface> surfaces = meshes.findSurfaces(object);
            REQUIRE(surfaces.size() == 1);
            return std::pair(surfaces.front().surface->indices.size(), surfaces.front().surface->vertices.size());
        };

        CHECK(countCorners("Mesh").first == k_leaves * 6);

        const auto [indices, vertices] = countCorners("Ground");
        CHECK(indices < model.packedMeshes.back().parts.front().indexCount);
        CHECK(vertices >= 4 * 32);
    }

    TEST_CASE("Basic shapes of every size are in the far version, big ones with more triangles")
    {
        FarMeshes meshes;

        const auto countCorners = [&](float scale)
        {
            FarObject ball;
            ball.primitive = Primitive::Sphere;
            ball.matrix = math::scale(math::identity(), math::Vec3(scale));
            meshes.addPrimitive(Primitive::Sphere, FarMeshes::findScale(ball.matrix));

            const FarVersion version = make(meshes, {ball});
            REQUIRE(version.mesh.parts.size() == 1);
            return version.mesh.parts.front().indexCount;
        };

        CHECK(countCorners(1.0f) < countCorners(7.3f));
        CHECK(countCorners(7.3f) < countCorners(100.0f));
    }

    TEST_CASE("Flat walls of a far version do not look round")
    {
        engine::assets::MeshData cube = engine::Primitives::cube(10.0f);

        for(engine::assets::MeshVertex& vertex : cube.vertices)
            vertex.normal = math::normalize(vertex.position);

        FarMeshes meshes;
        meshes.addModel(k_model, makeModelData(cube), {{"Mesh", {1.0f}}});
        CHECK(findWorstNormal(make(meshes, {makeObject({0.0f, 0.0f, 0.0f})})) > 0.99f);
    }

    TEST_CASE("Pieces of ground with different materials keep their common border")
    {
        constexpr float k_border = 16.0f;

        engine::assets::ModelData model = makeModelData(makeGround(0.0f, 0));
        model.packedMeshes.push_back(makeModelData(makeGround(k_border, 1)).packedMeshes.front());
        model.packedMeshes.back().name = "Other";

        FarMeshes meshes;
        meshes.addModel(k_model, model, {{"Mesh", {1.0f}}, {"Other", {1.0f}}});

        const FarObject ground = makeObject({0.0f, 0.0f, 0.0f});
        FarObject other = ground;
        other.mesh = "Other";

        const float border = k_border - FarMaker::getOrigin(k_middle).x;
        const float end = -FarMaker::getOrigin(k_middle).x;

        const FarVersion alone = make(meshes, {ground});
        CHECK(findBorder(alone, 0, border).size() < 33);

        const FarVersion both = make(meshes, {ground, other});
        REQUIRE(both.mesh.parts.size() == 2);
        CHECK(findBorder(both, 0, border).size() == 33);
        CHECK(findBorder(both, 1, border).size() == 33);
        CHECK(findBorder(both, 0, end).size() < 33);

        const FarVersion besideNeighbour = make(meshes, {ground}, {other});
        REQUIRE(besideNeighbour.mesh.parts.size() == 1);
        CHECK(findBorder(besideNeighbour, 0, border).size() == 33);
        CHECK(findBorder(besideNeighbour, 0, end).size() < 33);
    }

    TEST_CASE("Making a far version can be stopped")
    {
        const std::atomic<bool> cancelled{true};
        FarMeshes meshes;
        meshes.addPrimitive(Primitive::Cube, 1.0f);
        CHECK_FALSE(FarMaker(meshes).make(k_middle, std::vector{makeCube({0.0f, 0.0f, 0.0f})}, {}, cancelled));
    }

    TEST_CASE("Far versions are saved and read again")
    {
        const TestFolder folder;
        const FarCache cache(folder.getPath(), k_model);
        constexpr uint64_t k_key = 5;

        FarMeshes meshes;
        meshes.addPrimitive(Primitive::Cube, 1.0f);
        const FarVersion version = make(meshes, {makeCube({0.0f, 0.0f, 0.0f})});

        CHECK_FALSE(cache.isCurrent(k_middle, k_key));
        CHECK_FALSE(cache.load(k_middle));
        REQUIRE(cache.save(k_middle, k_key, version));
        CHECK(cache.isCurrent(k_middle, k_key));
        CHECK_FALSE(cache.isCurrent(k_middle, k_key + 1));

        const std::optional<FarVersion> loaded = cache.load(k_middle);
        REQUIRE(loaded);
        CHECK(loaded->materials == version.materials);
        CHECK(loaded->mesh.indexWords == version.mesh.indexWords);
        CHECK(loaded->mesh.vertices.size() == version.mesh.vertices.size());
        CHECK(loaded->mesh.parts.front().indexCount == version.mesh.parts.front().indexCount);

        REQUIRE(cache.save({1, 0}, k_key, FarVersion{}));
        REQUIRE(cache.load({1, 0}));
        CHECK(cache.load({1, 0})->isEmpty());

        CHECK(cache.removeOthers({{k_middle, {}}}) == 1);
        CHECK(cache.isCurrent(k_middle, k_key));
        CHECK_FALSE(cache.isCurrent({1, 0}, k_key));

        CHECK(FarCache::removeOutdated(folder.getPath(), {k_model}) == 0);
        CHECK(FarCache::removeOutdated(folder.getPath(), {k_paint}) > 0);
        CHECK_FALSE(std::filesystem::exists(cache.getFolder()));
    }

    TEST_CASE("A damaged far version is removed, so it gets made again")
    {
        FarWorld world;
        world.add(0.0f);
        REQUIRE(world.make() == 1);

        const std::filesystem::path file = world.getCache().getFile(FarWorld::k_near);
        std::filesystem::resize_file(file, std::filesystem::file_size(file) - 8);

        CHECK_FALSE(world.load(FarWorld::k_near));
        CHECK_FALSE(std::filesystem::exists(file));
        CHECK(world.make() == 1);
        CHECK(world.load(FarWorld::k_near));
    }

    TEST_CASE("Only changed cells get a new far version")
    {
        FarWorld world;
        Entity near = world.add(0.0f);
        world.add(FarWorld::k_farX);

        CHECK(world.make() == 2);
        CHECK(world.make() == 0);

        near.add<engine::components::PointLight>();
        CHECK(world.make() == 0);

        near.transform().position.x = 2.0f;
        CHECK(world.make() == 1);

        engine::components::OwnMaterials materials;
        materials.set(engine::Primitives::k_material, {k_paint, {}});
        near.add<engine::components::OwnMaterials>(materials);
        CHECK(world.make() == 1);
        REQUIRE(world.load(FarWorld::k_near));
        CHECK(world.load(FarWorld::k_near)->materials == std::vector<FarMaterial>{{{}, "Default", k_paint}});

        near.transform().position.x = FarWorld::k_farX + 4.0f;
        CHECK(world.make() == 1);
        CHECK_FALSE(world.load(FarWorld::k_near));
        CHECK(world.load(FarWorld::k_far)->mesh.parts.size() == 2);
    }

    TEST_CASE("Objects that can move or change are not in the far version")
    {
        FarWorld world;
        Entity body = world.add(0.0f);
        body.add<engine::components::RigidBody>();
        world.add(4.0f).setParent(body);
        world.add(8.0f).add<engine::components::Scripts>({{"Door"}});

        CHECK(world.make() == 1);
        REQUIRE(world.load(FarWorld::k_near));
        CHECK(world.load(FarWorld::k_near)->isEmpty());

        world.add(12.0f).add<engine::components::BoxCollider>();
        CHECK(world.make() == 1);
        CHECK(world.load(FarWorld::k_near)->mesh.parts.front().indexCount == 36);
    }

    TEST_CASE("A world that is loaded completely needs no far versions")
    {
        FarWorld world;
        world.add(0.0f);
        world.getScene().setWorldSettings({256.0f, true});

        CHECK(world.make() == 0);
        CHECK_FALSE(world.load(FarWorld::k_near));
    }

    TEST_CASE("Far versions import a model that is not in the cache yet")
    {
        FarWorld world;
        world.addModel(makeModel({}, {"Paper"}));

        Entity entity = world.getScene().createEntity();
        entity.add<engine::components::MissingMesh>({k_model, "Quad", {}});
        entity.transform().scale = math::Vec3(200.0f);

        CHECK(world.make() == 1);

        const std::optional<FarVersion> version = world.load(FarWorld::k_near);
        REQUIRE(version);
        REQUIRE(version->mesh.parts.size() == 1);
        CHECK(version->mesh.parts.front().indexCount == 6);
        CHECK(version->materials == std::vector<FarMaterial>{{k_model, "Paper", {}}});
        CHECK(engine::assets::ModelCache(world.getPath()).findFileSize(k_model) > 0);

        CHECK(world.make() == 0);
        world.addModel(makeModel({}, {"Cloth"}));
        CHECK(world.make() == 1);
        CHECK(world.load(FarWorld::k_near)->materials.front().name == "Cloth");
    }
} //namespace vlx::tests

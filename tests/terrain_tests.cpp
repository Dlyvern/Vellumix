#include "mesh_gpu_data.hpp"
#include "terrain_heights.hpp"
#include "terrain_hills.hpp"
#include "terrain_mesh_builder.hpp"
#include "terrain_meshes.hpp"
#include "test_folder.hpp"

#include "assets/mesh_packer.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/components/name.hpp"
#include "engine/components/own_materials.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/components/terrain.hpp"
#include "engine/components/terrain_generator.hpp"
#include "engine/components/terrain_shape.hpp"
#include "engine/primitives.hpp"
#include "engine/scene.hpp"
#include "engine/streaming/file_streamer.hpp"
#include "engine/world_cells.hpp"

#include "vellumix/core/thread_pool.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <future>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using engine::Entity;
    using engine::Scene;
    using engine::TerrainHeights;
    using engine::TerrainHills;
    using engine::components::OwnMaterials;
    using engine::components::StaticMesh;
    using engine::components::Terrain;
    using engine::components::TerrainGenerator;
    using engine::components::TerrainShape;

    class TestTerrain
    {
    public:
        TestTerrain() : m_scene("Main"), m_meshes(m_assets, m_threadPool)
        {

        }

        Entity add(float size)
        {
            Entity entity = m_scene.createEntity();
            entity.add<Terrain>({size});
            return entity;
        }

        void update(Scene* copy = nullptr)
        {
            const std::array<Scene*, 2> scenes{&m_scene, copy};
            m_meshes.update(std::span(scenes).first(copy ? 2 : 1));
        }

        const engine::assets::PackedMesh& make(Scene* copy = nullptr)
        {
            update(copy);
            return waitForMesh();
        }

        void finishOne(Scene* copy = nullptr)
        {
            const engine::assets::PackedMesh& packed = waitForMesh();

            engine::Mesh mesh;
            mesh.bounds = packed.bounds;
            mesh.sections.resize(packed.parts.size());

            ++m_madeCount;
            m_meshes.complete(std::move(mesh));
            update(copy);
        }

        void finish(Scene* copy = nullptr)
        {
            update(copy);

            while(m_meshes.isBusy())
                finishOne(copy);
        }

        const engine::Mesh* findMesh(Entity entity) const
        {
            const auto* staticMesh = entity.get<StaticMesh>();
            return staticMesh ? m_assets.get(staticMesh->mesh) : nullptr;
        }

        float getSize(Entity entity) const
        {
            const engine::Mesh* mesh = findMesh(entity);
            return mesh ? mesh->bounds.max.x - mesh->bounds.min.x : 0.0f;
        }

        float getHeight(Entity entity) const
        {
            const engine::Mesh* mesh = findMesh(entity);
            return mesh ? mesh->bounds.max.y - mesh->bounds.min.y : 0.0f;
        }

        Scene& getScene() { return m_scene; }
        engine::AssetStore& getAssets() { return m_assets; }
        engine::TerrainMeshes& getMeshes() { return m_meshes; }
        uint32_t getMadeCount() const { return m_madeCount; }

    private:
        const engine::assets::PackedMesh& waitForMesh()
        {
            const engine::assets::PackedMesh* packed = nullptr;

            while(!(packed = m_meshes.findFinished()))
                std::this_thread::yield();

            return *packed;
        }

        core::ThreadPool m_threadPool{2};
        engine::AssetStore m_assets;
        Scene m_scene;
        engine::TerrainMeshes m_meshes;
        uint32_t m_madeCount{0};
    };

    static TerrainHeights makeHills(float size, const TerrainGenerator& generator)
    {
        TerrainHeights heights(size);
        const TerrainHills hills(generator);

        for(uint32_t row = 0; row < heights.getPointsPerSide(); ++row)
        {
            for(uint32_t column = 0; column < heights.getPointsPerSide(); ++column)
                heights.set(column, row, hills.getHeight(heights.getPlace(column, row)));
        }

        return heights;
    }

    static std::vector<engine::assets::MeshLevel> getLevels(const engine::assets::MeshPart& part)
    {
        std::vector<engine::assets::MeshLevel> levels{{part.indexOffset, part.indexCount, 0.0f, part.groups}};
        levels.insert(levels.end(), part.levels.begin(), part.levels.end());
        return levels;
    }

    static std::array<math::Vec3, 3> getTriangle(const engine::assets::PackedMesh& mesh, const engine::assets::MeshPart& part, uint32_t index)
    {
        std::array<math::Vec3, 3> corners;

        for(uint32_t i = 0; i < 3; ++i)
            corners[i] = engine::assets::MeshPacker::unpackVertex(mesh, part.vertexOffset + engine::assets::MeshPacker::unpackIndex(mesh, index + i)).position;

        return corners;
    }

    static std::optional<float> findHeight(const engine::assets::PackedMesh& mesh, const engine::assets::MeshPart& part, const engine::assets::MeshLevel& level, const math::Vec2& place)
    {
        constexpr float k_tolerance = 0.001f;

        for(uint32_t i = level.indexOffset; i < level.indexOffset + level.indexCount; i += 3)
        {
            const std::array<math::Vec3, 3> corners = getTriangle(mesh, part, i);
            const math::Vec2 a(corners[0].x, corners[0].z);
            const math::Vec2 b = math::Vec2(corners[1].x, corners[1].z) - a;
            const math::Vec2 c = math::Vec2(corners[2].x, corners[2].z) - a;
            const math::Vec2 p = place - a;
            const float surface = b.x * c.y - b.y * c.x;

            if(std::abs(surface) < k_tolerance)
                continue;

            const float shareB = (p.x * c.y - p.y * c.x) / surface;
            const float shareC = (b.x * p.y - b.y * p.x) / surface;

            if(shareB >= -k_tolerance && shareC >= -k_tolerance && shareB + shareC <= 1.0f + k_tolerance)
                return corners[0].y + (corners[1].y - corners[0].y) * shareB + (corners[2].y - corners[0].y) * shareC;
        }

        return std::nullopt;
    }

    static float findSkirtBottom(const engine::assets::PackedMesh& mesh, const engine::assets::MeshPart& part, const engine::assets::MeshLevel& level, const math::Vec3& border)
    {
        constexpr float k_tolerance = 0.001f;

        float bottom = std::numeric_limits<float>::max();

        for(uint32_t i = level.indexOffset; i < level.indexOffset + level.indexCount; i += 3)
        {
            const std::array<math::Vec3, 3> corners = getTriangle(mesh, part, i);

            if(!std::ranges::all_of(corners, [&](const math::Vec3& corner) { return std::abs(corner.x - border.x) < k_tolerance; }))
                continue;

            for(uint32_t edge = 0; edge < 3; ++edge)
            {
                const math::Vec3& from = corners[edge];
                const math::Vec3& to = corners[(edge + 1) % 3];

                if(std::min(from.z, to.z) > border.z + k_tolerance || std::max(from.z, to.z) < border.z - k_tolerance)
                    continue;

                const float length = to.z - from.z;
                const float share = std::abs(length) < k_tolerance ? 0.0f : std::clamp((border.z - from.z) / length, 0.0f, 1.0f);
                bottom = std::min({bottom, from.y + (to.y - from.y) * share, std::abs(length) < k_tolerance ? to.y : bottom});
            }
        }

        return bottom;
    }

    TEST_CASE("Thread pool: forEach runs every number once, also from inside a task, and passes on an error")
    {
        core::ThreadPool threadPool{2};
        std::array<std::atomic<uint32_t>, 500> runs{};

        threadPool.forEach(static_cast<uint32_t>(runs.size()), [&runs](uint32_t i) { ++runs[i]; });
        CHECK(std::ranges::all_of(runs, [](const std::atomic<uint32_t>& count) { return count == 1; }));

        std::vector<std::future<void>> tasks;

        for(uint32_t task = 0; task < 8; ++task)
            tasks.push_back(threadPool.submit([&] { threadPool.forEach(static_cast<uint32_t>(runs.size()), [&runs](uint32_t i) { ++runs[i]; }); }));

        for(std::future<void>& task : tasks)
            task.get();

        CHECK(std::ranges::all_of(runs, [](const std::atomic<uint32_t>& count) { return count == 9; }));

        threadPool.forEach(0, [](uint32_t) { FAIL("Nothing to do"); });
        CHECK_THROWS_AS(threadPool.forEach(50, [](uint32_t i) { if(i == 20) throw std::runtime_error("test"); }), std::runtime_error);
    }

    TEST_CASE("Terrain: the plane faces up and its middle is the middle of the entity")
    {
        const engine::assets::MeshData plane = engine::Primitives::plane(100.0f);
        math::Vec3 sum(0.0f);

        REQUIRE(plane.vertices.size() == 4);
        REQUIRE(plane.indices.size() == 6);

        for(const engine::assets::MeshVertex& vertex : plane.vertices)
            sum += vertex.position;

        CHECK(sum == math::Vec3(0.0f));

        for(size_t i = 0; i < plane.indices.size(); i += 3)
        {
            const math::Vec3& a = plane.vertices[plane.indices[i]].position;
            const math::Vec3& b = plane.vertices[plane.indices[i + 1]].position;
            const math::Vec3& c = plane.vertices[plane.indices[i + 2]].position;

            CHECK(math::cross(b - a, c - a).y == doctest::Approx(10000.0f));
        }
    }

    TEST_CASE("Terrain: the ground gets a mesh of its size, and a new one only when the size changes")
    {
        TestTerrain test;
        Entity terrain = test.add(512.0f);

        test.finish();
        test.finish();
        CHECK(test.getSize(terrain) == 512.0f);
        CHECK(test.getMadeCount() == 1);
        CHECK(test.findMesh(terrain)->isTerrain);

        terrain.get<Terrain>()->size = 1024.0f;
        test.finish();
        CHECK(test.getSize(terrain) == 1024.0f);
        CHECK(test.getMadeCount() == 2);
        CHECK(test.getAssets().getMeshCount() == 1);

        terrain.get<Terrain>()->size = -5.0f;
        test.finish();
        CHECK(test.getSize(terrain) == Terrain::k_smallestSize);

        terrain.get<Terrain>()->size = std::numeric_limits<float>::quiet_NaN();
        test.finish();
        CHECK(test.getSize(terrain) == Terrain::k_smallestSize);
    }

    TEST_CASE("Terrain: the generator makes hills, and without it the ground is flat again")
    {
        TestTerrain test;
        Entity terrain = test.add(256.0f);
        terrain.add<TerrainGenerator>({40.0f, 50.0f, 7});

        test.finish();
        CHECK(test.getSize(terrain) == 256.0f);
        CHECK(test.getHeight(terrain) > 10.0f);
        CHECK(test.getHeight(terrain) <= 40.0f);
        CHECK(test.findMesh(terrain)->sections.size() == 4);

        const engine::MeshId before = terrain.get<StaticMesh>()->mesh;
        terrain.get<TerrainGenerator>()->seed = 8;
        test.finish();
        CHECK(terrain.get<StaticMesh>()->mesh != before);
        CHECK(test.getMadeCount() == 2);
        CHECK(test.getAssets().getMeshCount() == 1);

        terrain.remove<TerrainGenerator>();
        test.finish();
        CHECK(test.getHeight(terrain) == 0.0f);
        CHECK(test.findMesh(terrain)->sections.size() == 1);
    }

    TEST_CASE("Terrain: shapes change the ground, and only when they can")
    {
        TestTerrain test;
        Entity terrain = test.add(256.0f);
        terrain.transform().position = {1000.0f, 50.0f, 0.0f};
        test.finish();
        CHECK(test.getHeight(terrain) == 0.0f);

        Entity group = test.getScene().createEntity();
        Entity shape = test.getScene().createEntity();
        shape.setParent(group);
        shape.add<TerrainShape>({.size = 100.0f, .height = 30.0f});
        test.finish();
        CHECK(test.getHeight(terrain) == 0.0f);
        CHECK(test.getMadeCount() == 1);

        group.transform().position = {1000.0f, 0.0f, 0.0f};
        test.finish();
        CHECK(test.getHeight(terrain) == doctest::Approx(30.05f));
        CHECK(test.getMadeCount() == 2);

        group.transform().position.y = 20.0f;
        test.finish();
        CHECK(test.getMadeCount() == 2);

        shape.get<TerrainShape>()->mode = TerrainShape::Mode::Flat;
        test.finish();
        CHECK(test.findMesh(terrain)->bounds.max.y == doctest::Approx(0.0f));
        CHECK(test.getMadeCount() == 3);

        group.transform().position.y = 45.0f;
        test.finish();
        CHECK(test.findMesh(terrain)->bounds.max.y == doctest::Approx(25.0f));

        shape.destroy();
        test.finish();
        CHECK(test.getHeight(terrain) == 0.0f);
        CHECK(test.findMesh(terrain)->sections.size() == 1);
        CHECK(test.getAssets().getMeshCount() == 1);
    }

    TEST_CASE("Terrain: a shape changes only the ground of its own scene, and the hills stay around it")
    {
        TestTerrain test;
        Entity edited = test.add(256.0f);
        edited.add<TerrainGenerator>({40.0f, 50.0f, 7});
        test.finish();
        const float before = test.getHeight(edited);

        std::unique_ptr<Scene> copy = test.getScene().clone();
        Entity played(copy.get(), edited.getId());
        copy->createEntity().add<TerrainShape>({.size = 100.0f, .height = 200.0f});
        test.finish(copy.get());

        CHECK(test.getHeight(played) > 200.0f);
        CHECK(test.getHeight(played) < 200.0f + before + 1.0f);
        CHECK(test.getHeight(edited) == before);
    }

    TEST_CASE("Terrain: one picture covers the same metres on flat ground and on hills, counted from the corner of the map")
    {
        constexpr float k_textureSize = 2.5f;

        for(const bool hasHills : {false, true})
        {
            CAPTURE(hasHills);

            TestTerrain test;
            Entity terrain = test.add(200.0f);
            terrain.get<Terrain>()->textureSize = k_textureSize;

            if(hasHills)
                terrain.add<TerrainGenerator>({40.0f, 50.0f, 7});

            const engine::assets::PackedMesh& mesh = test.make();
            REQUIRE(mesh.parts.size() == (hasHills ? 4 : 1));
            float worst = 0.0f;

            for(uint32_t i = 0; i < mesh.vertices.size(); ++i)
            {
                const engine::assets::MeshVertex vertex = engine::assets::MeshPacker::unpackVertex(mesh, i);
                const math::Vec2 difference = vertex.uv * k_textureSize - math::Vec2(vertex.position.x + 100.0f, vertex.position.z + 100.0f);
                worst = std::max({worst, std::abs(difference.x), std::abs(difference.y)});
            }

            CHECK(worst < 0.001f);

            for(const engine::assets::MeshPart& part : mesh.parts)
                CHECK(part.textureDensity == doctest::Approx(1.0f / k_textureSize));
        }
    }

    TEST_CASE("Terrain: a new texture size makes the ground again, and values that make no sense are limited")
    {
        TestTerrain test;
        Entity terrain = test.add(128.0f);

        test.finish();
        CHECK(test.getMadeCount() == 1);

        terrain.get<Terrain>()->textureSize = 8.0f;
        test.finish();
        CHECK(test.getMadeCount() == 2);
        CHECK(test.getAssets().getMeshCount() == 1);

        for(const float textureSize : {0.0f, -3.0f, std::numeric_limits<float>::quiet_NaN()})
        {
            terrain.get<Terrain>()->textureSize = textureSize;
            const engine::assets::PackedMesh& mesh = test.make();
            CHECK(mesh.parts.front().textureDensity == doctest::Approx(1.0f / Terrain::k_smallestTexture));
            test.finishOne();

            terrain.get<Terrain>()->textureSize = 8.0f;
            test.finish();
        }
    }

    TEST_CASE("Terrain: a new steep angle only changes the picture, the ground is not made again")
    {
        TestTerrain test;
        Entity terrain = test.add(128.0f);

        test.finish();
        terrain.get<Terrain>()->steepAngle = 60.0f;
        test.finish();

        CHECK(test.getMadeCount() == 1);
    }

    TEST_CASE("Terrain: the steep material comes in softly around the steep angle")
    {
        const engine::GroundGpuData ground = engine::GroundGpuData::make(3, 35.0f, 0.25f);

        CHECK(ground.steepMaterial == 3);
        CHECK(ground.uvPerMetre == 0.25f);
        CHECK(math::degrees(std::acos(ground.gentleCosine)) == doctest::Approx(30.0f));
        CHECK(math::degrees(std::acos(ground.steepCosine)) == doctest::Approx(40.0f));
        CHECK(engine::GroundGpuData{}.steepMaterial == engine::GroundGpuData::k_noMaterial);

        for(const float angle : {Terrain::k_smallestAngle, Terrain::k_largestAngle})
        {
            const engine::GroundGpuData limit = engine::GroundGpuData::make(0, angle, 1.0f);
            CHECK(limit.steepCosine < limit.gentleCosine);
        }
    }

    TEST_CASE("Terrain: the ground shows its own material under the name that scripts use")
    {
        TestTerrain test;
        engine::AssetStore& assets = test.getAssets();
        const engine::MaterialId gray = test.getMeshes().getMaterial();

        engine::Material grass;
        grass.name = "Grass";
        grass.source = engine::assets::AssetId{1};
        const engine::MaterialId grassId = assets.add(std::move(grass));

        Entity terrain = test.add(64.0f);
        CHECK(terrain.add<OwnMaterials>().replace(gray, assets) == gray);

        terrain.get<OwnMaterials>()->set(Terrain::k_material, {engine::assets::AssetId{1}, "Grass.vlxmaterial"});
        CHECK(terrain.get<OwnMaterials>()->replace(gray, assets) == grassId);

        terrain.get<OwnMaterials>()->reset(Terrain::k_material);
        CHECK(terrain.get<OwnMaterials>()->replace(gray, assets) == gray);
    }

    TEST_CASE("Terrain: the old ground stays until the new one is ready, also while a value keeps changing")
    {
        TestTerrain test;
        Entity terrain = test.add(64.0f);
        test.finish();

        terrain.get<Terrain>()->size = 65.0f;
        test.update();
        CHECK(test.getMeshes().isBusy());
        CHECK(test.getSize(terrain) == 64.0f);

        terrain.get<Terrain>()->size = 66.0f;
        test.update();
        terrain.get<Terrain>()->size = 67.0f;
        test.finishOne();
        CHECK(test.getSize(terrain) == 65.0f);
        CHECK(test.getMeshes().isBusy());

        test.finish();
        CHECK(test.getSize(terrain) == 67.0f);
        CHECK(test.getMadeCount() == 3);
        CHECK(test.getAssets().getMeshCount() == 1);
    }

    TEST_CASE("Terrain: without the component or the entity the ground is gone")
    {
        TestTerrain test;
        Entity first = test.add(512.0f);
        Entity second = test.add(1024.0f);
        test.finish();
        CHECK(test.getSize(first) == 512.0f);
        CHECK(test.getSize(second) == 1024.0f);

        first.remove<Terrain>();
        second.destroy();
        test.finish();

        CHECK(first.isValid());
        CHECK_FALSE(first.get<StaticMesh>());
        CHECK(test.getAssets().getMeshCount() == 0);
    }

    TEST_CASE("Terrain: a ground that is lost while it is made does no harm")
    {
        TestTerrain test;
        Entity first = test.add(64.0f);
        Entity second = test.add(64.0f);
        test.update();

        first.destroy();
        second.remove<Terrain>();
        test.update();
        test.finish();

        CHECK_FALSE(second.get<StaticMesh>());
        CHECK_FALSE(test.getMeshes().isBusy());
        CHECK(test.getAssets().getMeshCount() == 0);
    }

    TEST_CASE("Terrain: the played copy of a scene shares the ground and can change it alone")
    {
        TestTerrain test;
        Entity edited = test.add(512.0f);
        test.finish();

        std::unique_ptr<Scene> copy = test.getScene().clone();
        Entity played(copy.get(), edited.getId());
        test.finish(copy.get());
        CHECK(test.getSize(played) == 512.0f);
        CHECK(test.getMadeCount() == 1);

        played.add<TerrainGenerator>({30.0f, 100.0f, 3});
        test.finish(copy.get());
        CHECK(test.getHeight(played) > 5.0f);
        CHECK(test.getHeight(edited) == 0.0f);

        played.remove<Terrain>();
        test.finish(copy.get());
        CHECK_FALSE(played.get<StaticMesh>());
        CHECK(test.getSize(edited) == 512.0f);

        copy.reset();
        test.finish();
        CHECK(test.getSize(edited) == 512.0f);
    }

    TEST_CASE("Terrain: after all assets were unloaded the ground is made again")
    {
        TestTerrain test;
        Entity terrain = test.add(512.0f);
        test.finish();

        test.getMeshes().clear();
        test.getAssets().clear();
        test.finish();

        CHECK(test.getSize(terrain) == 512.0f);
        CHECK(test.getMadeCount() == 2);
    }

    TEST_CASE("Terrain: the points are at most one metre apart and cover the whole size")
    {
        for(const float size : {1.0f, 100.0f, 128.0f, 130.0f, 1000.5f, 2048.0f})
        {
            const TerrainHeights heights(size);
            const uint32_t last = heights.getPointsPerSide() - 1;
            const float spacing = heights.getPlace(1, 0).x - heights.getPlace(0, 0).x;

            CHECK(heights.getPlace(0, 0) == math::Vec2(size * -0.5f));
            CHECK(heights.getPlace(last, last).x == doctest::Approx(size * 0.5f));
            CHECK(heights.getStepsPerPiece() <= TerrainHeights::k_largestPiece);
            CHECK(spacing <= 1.001f);
        }

        CHECK(TerrainHeights(2048.0f).getPiecesPerSide() == 16);
        CHECK(TerrainHeights(2048.0f).getPointsPerSide() == 2049);
    }

    TEST_CASE("Terrain: hills depend only on the values and the place")
    {
        const TerrainGenerator generator{60.0f, 400.0f, 1};
        const TerrainHills hills(generator);
        const TerrainHills same(generator);
        const TerrainHills otherSeed({60.0f, 400.0f, 2});
        const TerrainHills twiceAsHigh({120.0f, 400.0f, 1});

        float lowest = std::numeric_limits<float>::max();
        float highest = std::numeric_limits<float>::lowest();
        float steepest = 0.0f;
        uint32_t differentCount = 0;

        for(int32_t z = -2000; z <= 2000; z += 40)
        {
            for(int32_t x = -2000; x <= 2000; x += 40)
            {
                const math::Vec2 place(x, z);
                const float height = hills.getHeight(place);

                lowest = std::min(lowest, height);
                highest = std::max(highest, height);
                steepest = std::max(steepest, std::abs(hills.getHeight(place + math::Vec2(1.0f, 0.0f)) - height));
                differentCount += std::abs(otherSeed.getHeight(place) - height) > 1.0f;

                REQUIRE(same.getHeight(place) == height);
                REQUIRE(twiceAsHigh.getHeight(place) == doctest::Approx(height * 2.0f));
            }
        }

        CHECK(lowest >= 0.0f);
        CHECK(lowest < 6.0f);
        CHECK(highest <= 60.0f);
        CHECK(highest > 40.0f);
        CHECK(steepest < 1.5f);
        CHECK(differentCount > 7000);
    }

    TEST_CASE("Terrain: the same values give the same hills on every computer and in every version")
    {
        const TerrainHills hills({60.0f, 400.0f, 1});

        CHECK(hills.getHeight({0.0f, 0.0f}) == doctest::Approx(22.5f).epsilon(0.00001));
        CHECK(hills.getHeight({100.0f, 50.0f}) == doctest::Approx(22.335939f).epsilon(0.00001));
        CHECK(hills.getHeight({-731.0f, 412.0f}) == doctest::Approx(9.910618f).epsilon(0.00001));
        CHECK(hills.getHeight({1000.0f, -1000.0f}) == doctest::Approx(7.931843f).epsilon(0.00001));
    }

    TEST_CASE("Terrain: the mesh of the hills has no gaps, faces up and its groups hold their triangles")
    {
        const TerrainHeights heights = makeHills(200.0f, {40.0f, 60.0f, 5});
        core::ThreadPool threadPool{2};
        const engine::assets::PackedMesh mesh = engine::TerrainMeshBuilder(heights, 1.0f, threadPool).build();

        const uint32_t steps = heights.getStepsPerPiece();
        const uint32_t groundPoints = (steps + 1) * (steps + 1);
        const uint32_t pointsPerPiece = groundPoints + 4 * (steps + 1);

        REQUIRE(mesh.parts.size() == 4);
        REQUIRE(mesh.vertices.size() == size_t{4} * pointsPerPiece);
        CHECK(mesh.hasShortIndices);

        uint32_t wrongPlaces = 0;
        uint32_t wrongSides = 0;
        uint32_t outsideGroups = 0;
        uint32_t outsideBounds = 0;

        for(uint32_t piece = 0; piece < mesh.parts.size(); ++piece)
        {
            const engine::assets::MeshPart& part = mesh.parts[piece];
            const uint32_t firstColumn = piece % 2 * steps;
            const uint32_t firstRow = piece / 2 * steps;

            REQUIRE(part.vertexOffset == piece * pointsPerPiece);
            REQUIRE(part.bounds);

            for(uint32_t i = 0; i < pointsPerPiece; ++i)
            {
                const engine::assets::MeshVertex vertex = engine::assets::MeshPacker::unpackVertex(mesh, part.vertexOffset + i);
                outsideBounds += !math::contains(*part.bounds, vertex.position) || !math::contains(mesh.bounds, vertex.position);

                if(i < groundPoints)
                    wrongPlaces += math::length(vertex.position - heights.getPosition(firstColumn + i % (steps + 1), firstRow + i / (steps + 1))) > 0.001f;
            }

            uint32_t step = 1;

            for(const engine::assets::MeshLevel& level : getLevels(part))
            {
                uint32_t upCount = 0;
                uint32_t nextIndex = 0;

                for(uint32_t g = level.groups.first; g < level.groups.first + level.groups.count; ++g)
                {
                    const engine::assets::TriangleGroup& group = mesh.groups[g];
                    REQUIRE(group.indexCount <= 512 * 3);
                    REQUIRE(group.indexOffset == nextIndex);
                    nextIndex += group.indexCount;

                    for(uint32_t i = 0; i < group.indexCount; i += 3)
                    {
                        const std::array<math::Vec3, 3> corners = getTriangle(mesh, part, level.indexOffset + group.indexOffset + i);
                        const math::Vec3 facing = math::cross(corners[1] - corners[0], corners[2] - corners[0]);
                        const math::Vec3 outward = corners[0] - math::center(*part.bounds);

                        if(facing.y > 0.001f)
                            ++upCount;
                        else
                            wrongSides += facing.y < -0.001f || facing.x * outward.x + facing.z * outward.z < 0.0f;

                        if(facing == math::Vec3(0.0f))
                            continue;

                        for(const math::Vec3& corner : corners)
                            outsideGroups += math::length(corner - group.center) > group.radius * 1.001f;
                    }
                }

                CHECK(nextIndex == level.indexCount);
                CHECK(upCount == steps / step * (steps / step) * 2);
                step *= 2;
            }

            CHECK(step == 32);
        }

        CHECK(wrongPlaces == 0);
        CHECK(wrongSides == 0);
        CHECK(outsideGroups == 0);
        CHECK(outsideBounds == 0);

        uint32_t gapCount = 0;

        for(uint32_t row = 0; row <= steps; ++row)
        {
            const auto& left = mesh.vertices[mesh.parts[0].vertexOffset + row * (steps + 1) + steps];
            const auto& right = mesh.vertices[mesh.parts[1].vertexOffset + row * (steps + 1)];
            gapCount += left.positionAndNormal != right.positionAndNormal || left.uv != right.uv;
        }

        CHECK(gapCount == 0);
    }

    TEST_CASE("Terrain: a simpler version is never farther from the real ground than its error says")
    {
        const TerrainHeights heights = makeHills(200.0f, {40.0f, 60.0f, 5});
        core::ThreadPool threadPool{2};
        const engine::assets::PackedMesh mesh = engine::TerrainMeshBuilder(heights, 1.0f, threadPool).build();
        const uint32_t steps = heights.getStepsPerPiece();

        for(uint32_t piece = 0; piece < mesh.parts.size(); ++piece)
        {
            const engine::assets::MeshPart& part = mesh.parts[piece];
            REQUIRE(part.levels.size() == 4);

            float previousError = 0.0f;

            for(const engine::assets::MeshLevel& level : part.levels)
            {
                uint32_t coveredCount = 0;
                float farthest = 0.0f;

                for(uint32_t row = 0; row <= steps; ++row)
                {
                    for(uint32_t column = 0; column <= steps; ++column)
                    {
                        const math::Vec3 real = heights.getPosition(piece % 2 * steps + column, piece / 2 * steps + row);
                        const std::optional<float> height = findHeight(mesh, part, level, {real.x, real.z});

                        coveredCount += height.has_value();
                        farthest = std::max(farthest, std::abs(height.value_or(0.0f) - real.y));
                    }
                }

                CHECK(coveredCount == (steps + 1) * (steps + 1));
                CHECK(farthest > 0.0f);
                CHECK(farthest <= level.error + 0.001f);
                CHECK(level.error > previousError);
                previousError = level.error;
            }
        }
    }

    TEST_CASE("Terrain: the hanging edge of a piece closes the gap to every version of its neighbour")
    {
        const TerrainHeights heights = makeHills(200.0f, {40.0f, 60.0f, 5});
        core::ThreadPool threadPool{2};
        const engine::assets::PackedMesh mesh = engine::TerrainMeshBuilder(heights, 1.0f, threadPool).build();
        const uint32_t steps = heights.getStepsPerPiece();

        const engine::assets::MeshPart& left = mesh.parts[0];
        const engine::assets::MeshPart& right = mesh.parts[1];

        uint32_t openCount = 0;
        float widestGap = 0.0f;

        for(const engine::assets::MeshLevel& leftLevel : getLevels(left))
        {
            for(const engine::assets::MeshLevel& rightLevel : getLevels(right))
            {
                for(uint32_t row = 0; row <= steps; ++row)
                {
                    const math::Vec3 border = heights.getPosition(steps, row);
                    const std::optional<float> leftHeight = findHeight(mesh, left, leftLevel, {border.x, border.z});
                    const std::optional<float> rightHeight = findHeight(mesh, right, rightLevel, {border.x, border.z});
                    REQUIRE(leftHeight);
                    REQUIRE(rightHeight);

                    const bool isLeftHigher = *leftHeight > *rightHeight;
                    const float bottom = isLeftHigher ? findSkirtBottom(mesh, left, leftLevel, border) : findSkirtBottom(mesh, right, rightLevel, border);

                    openCount += bottom > std::min(*leftHeight, *rightHeight) - 0.01f;
                    widestGap = std::max(widestGap, std::abs(*leftHeight - *rightHeight));
                }
            }
        }

        CHECK(widestGap > 0.1f);
        CHECK(openCount == 0);

        for(uint32_t row = 0; row <= steps; row += TerrainHeights::k_coarsestStep)
        {
            const math::Vec3 rim = heights.getPosition(0, row);
            CHECK(findSkirtBottom(mesh, left, getLevels(left).front(), rim) == doctest::Approx(rim.y).epsilon(0.0001));
        }
    }

    TEST_CASE("Terrain: every size has whole pieces for the simplest version")
    {
        for(const float size : {1.0f, 20.0f, 100.0f, 127.5f, 130.0f, 200.0f, 1000.5f, 2048.0f, 4096.0f})
        {
            CHECK(TerrainHeights(size).getStepsPerPiece() % TerrainHeights::k_coarsestStep == 0);
            CHECK(TerrainHeights(size).getStepsPerPiece() <= TerrainHeights::k_largestPiece);
        }

        core::ThreadPool threadPool{2};
        const TerrainHeights heights = makeHills(1.0f, {1.0f, 10.0f, 3});
        const engine::assets::PackedMesh mesh = engine::TerrainMeshBuilder(heights, 1.0f, threadPool).build();

        REQUIRE(mesh.parts.size() == 1);
        CHECK(mesh.parts.front().levels.size() == 4);
        CHECK(mesh.parts.front().levels.back().groups.count == 5);
    }

    TEST_CASE("Terrain: the scene file keeps the size, the material, the hills and the shapes, and they belong to no cell")
    {
        const TestFolder folder;
        const std::filesystem::path path = folder.getPath() / "world.vlxscene";

        engine::AssetStore assets;
        engine::assets::AssetDatabase database;
        engine::FileStreamer streamer{2};
        const engine::SceneMeshes meshes{[](engine::Primitive) { return engine::MeshId{}; }, [](std::span<const engine::assets::AssetId>) {}, [] {}, [](std::span<const engine::Entity>) {}, [](engine::Entity) { return false; }};
        const TerrainGenerator hills{75.5f, 320.0f, 4'000'000'123u};
        const engine::assets::AssetReference grass{engine::assets::AssetId{77}, "Materials/Grass.vlxmaterial"};
        const engine::assets::AssetReference rock{engine::assets::AssetId{78}, "Materials/Rock.vlxmaterial"};

        Scene written("Written");
        Entity terrain = written.createEntity();
        terrain.transform().position = {1000.0f, 3.0f, 0.0f};
        terrain.add<engine::components::Name>({"Terrain"});
        terrain.add<Terrain>({.size = 768.0f, .textureSize = 3.5f, .steepAngle = 47.5f});
        OwnMaterials& materials = terrain.add<OwnMaterials>();
        materials.set(Terrain::k_material, grass);
        materials.set(Terrain::k_steepMaterial, rock);
        terrain.add<TerrainGenerator>(hills);

        const std::array<TerrainShape, 2> shapes{{{120.0f, -14.5f, 0.25f, TerrainShape::Mode::Add}, {80.0f, 2.0f, 0.75f, TerrainShape::Mode::Flat}}};

        for(const TerrainShape& shape : shapes)
        {
            Entity entity = written.createEntity();
            entity.transform().position = {-700.0f, 0.0f, 0.0f};
            entity.add<TerrainShape>(shape);
        }

        engine::WorldCells writer(streamer, assets, database, meshes);
        writer.setScene(&written);
        REQUIRE(writer.save(path));
        CHECK(writer.getCells().empty());

        Scene read("Read");
        engine::WorldCells reader(streamer, assets, database, meshes);
        reader.setScene(&read);
        REQUIRE(reader.open(path));

        uint32_t count = 0;

        read.each<Terrain>([&](Entity entity, const Terrain& found)
        {
            ++count;
            CHECK(found.size == 768.0f);
            CHECK(found.textureSize == 3.5f);
            CHECK(found.steepAngle == 47.5f);
            REQUIRE(entity.get<OwnMaterials>());
            REQUIRE(entity.get<OwnMaterials>()->find(Terrain::k_material));
            CHECK(*entity.get<OwnMaterials>()->find(Terrain::k_material) == grass);
            REQUIRE(entity.get<OwnMaterials>()->find(Terrain::k_steepMaterial));
            CHECK(*entity.get<OwnMaterials>()->find(Terrain::k_steepMaterial) == rock);
            CHECK(entity.getTransform().position == math::Vec3(1000.0f, 3.0f, 0.0f));
            REQUIRE(entity.get<TerrainGenerator>());
            CHECK(*entity.get<TerrainGenerator>() == hills);
        });

        CHECK(count == 1);

        std::vector<TerrainShape> found;
        read.each<TerrainShape>([&](Entity, const TerrainShape& shape) { found.push_back(shape); });
        REQUIRE(found.size() == shapes.size());

        for(const TerrainShape& shape : shapes)
            CHECK(std::ranges::find(found, shape) != found.end());
    }
} //namespace vlx::tests

#include "render_decal.hpp"
#include "scripted_project.hpp"
#include "test_folder.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/components/decal.hpp"
#include "engine/components/life_span.hpp"
#include "engine/game_libraries.hpp"
#include "engine/input/input_map.hpp"
#include "engine/scene.hpp"
#include "engine/script/script_materials.hpp"
#include "engine/script/script_registry.hpp"
#include "engine/spawn_decal.hpp"

#include "vellumix/math/math.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <random>
#include <vector>

namespace vlx::tests
{
    using engine::Entity;
    using engine::NewDecal;
    using engine::RenderDecal;
    using engine::Scene;
    using engine::assets::AssetId;
    using engine::assets::AssetReference;
    using engine::components::Decal;
    using engine::components::LifeSpan;
    using engine::script::ScriptMaterials;
    using engine::script::ScriptRegistry;

    static void checkNear(const math::Vec3& found, const math::Vec3& expected)
    {
        CAPTURE(found.x);
        CAPTURE(found.y);
        CAPTURE(found.z);
        CHECK(math::length(found - expected) < 0.0005f);
    }

    static math::Vec3 findPlace(Entity decal, const math::Vec3& inBox)
    {
        return math::Vec3(decal.get<Decal>()->getBox(decal.getWorldMatrix()) * math::Vec4(inBox, 1.0f));
    }

    TEST_CASE("Spawn decal: it lies on the surface, its top points up on walls and away from the south on floors")
    {
        const auto check = [](const math::Vec3& normal, const math::Vec3& expectedTop)
        {
            Scene scene("Test");
            const Entity decal = engine::spawnDecal(scene, {.position = {1.0f, 2.0f, 3.0f}, .normal = normal, .size = {2.0f, 4.0f, 1.0f}});
            const math::Vec3 facing = math::normalize(normal);

            checkNear(findPlace(decal, math::Vec3(0.0f)), {1.0f, 2.0f, 3.0f});
            checkNear(findPlace(decal, {0.0f, 0.0f, 0.5f}), math::Vec3(1.0f, 2.0f, 3.0f) + facing * 0.5f);
            checkNear(findPlace(decal, {0.0f, 0.5f, 0.0f}), math::Vec3(1.0f, 2.0f, 3.0f) + expectedTop * 2.0f);
            checkNear(findPlace(decal, {0.5f, 0.0f, 0.0f}), math::Vec3(1.0f, 2.0f, 3.0f) + math::cross(expectedTop, facing));
        };

        check({0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f});
        check({-5.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
        check({0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, -1.0f});
        check({0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, -1.0f});
        check({0.0f, 1.0f, 1.0f}, math::normalize(math::Vec3(0.0f, 1.0f, -1.0f)));
    }

    TEST_CASE("Spawn decal: a wished top and a turn change the picture, not the surface")
    {
        Scene scene("Test");
        const math::Vec3 up(0.0f, 1.0f, 0.0f);

        const Entity footprint = engine::spawnDecal(scene, {.normal = up, .size = math::Vec3(2.0f), .top = {3.0f, 5.0f, 0.0f}});
        checkNear(findPlace(footprint, {0.0f, 0.5f, 0.0f}), {1.0f, 0.0f, 0.0f});
        checkNear(findPlace(footprint, {0.0f, 0.0f, 0.5f}), up);

        const Entity unusableTop = engine::spawnDecal(scene, {.normal = up, .size = math::Vec3(2.0f), .top = up});
        checkNear(findPlace(unusableTop, {0.0f, 0.5f, 0.0f}), {0.0f, 0.0f, -1.0f});

        const Entity turned = engine::spawnDecal(scene, {.normal = {0.0f, 0.0f, 1.0f}, .size = math::Vec3(2.0f), .turn = 90.0f});
        checkNear(findPlace(turned, {0.0f, 0.5f, 0.0f}), {-1.0f, 0.0f, 0.0f});
        checkNear(findPlace(turned, {0.0f, 0.0f, 0.5f}), {0.0f, 0.0f, 1.0f});

        const Entity withoutNormal = engine::spawnDecal(scene, {.normal = math::Vec3(0.0f), .size = math::Vec3(2.0f)});
        checkNear(findPlace(withoutNormal, {0.0f, 0.0f, 0.5f}), up);
    }

    TEST_CASE("Spawn decal: it gets its material, and a life span only when it needs one")
    {
        Scene scene("Test");
        const AssetReference blood{AssetId{7}, {}};
        Entity stays =engine::spawnDecal(scene, {.material = blood});
        CHECK(stays.get<Decal>()->material == blood);
        CHECK(stays.get<Decal>()->size == Decal{}.size);
        CHECK_FALSE(stays.get<LifeSpan>());

        Entity leaves =engine::spawnDecal(scene, {.lifeSpan = 8.0f, .fadeIn = 0.5f, .fadeOut = 2.0f});
        REQUIRE(leaves.get<LifeSpan>());
        CHECK(*leaves.get<LifeSpan>() == LifeSpan{.seconds = 8.0f, .fadeIn = 0.5f, .fadeOut = 2.0f});

        Entity appears =engine::spawnDecal(scene, {.fadeIn = 0.5f});
        REQUIRE(appears.get<LifeSpan>());
        CHECK_FALSE(appears.get<LifeSpan>()->isOver());
    }

    TEST_CASE("Spawn decal: on a moving object it keeps its place and size there and follows it")
    {
        Scene scene("Test");
        Entity door = scene.createEntity();
        door.transform().position = {10.0f, 0.0f, 0.0f};
        door.transform().rotation = math::angleAxis(math::radians(90.0f), math::Vec3(0.0f, 1.0f, 0.0f));
        door.transform().scale = math::Vec3(4.0f);

        const Entity splat = engine::spawnDecalAttached(door, {.position = {10.0f, 1.0f, 2.0f}, .normal = {0.0f, 0.0f, 1.0f}, .size = math::Vec3(1.0f)});
        REQUIRE(splat.getParent() == door);
        checkNear(findPlace(splat, math::Vec3(0.0f)), {10.0f, 1.0f, 2.0f});
        checkNear(findPlace(splat, {0.0f, 0.5f, 0.0f}), {10.0f, 1.5f, 2.0f});
        checkNear(findPlace(splat, {0.0f, 0.0f, 0.5f}), {10.0f, 1.0f, 2.5f});

        door.transform().position.y = 5.0f;
        door.transform().rotation = math::angleAxis(math::radians(180.0f), math::Vec3(0.0f, 1.0f, 0.0f));
        checkNear(findPlace(splat, math::Vec3(0.0f)), {12.0f, 6.0f, 0.0f});
        checkNear(findPlace(splat, {0.0f, 0.0f, 0.5f}), {12.5f, 6.0f, 0.0f});

        door.destroy();
        CHECK_FALSE(splat.isValid());
        CHECK_FALSE(engine::spawnDecalAttached(door, {}).isValid());
    }

    TEST_CASE("Render decal: a newer one lies on top, in the same order in every frame")
    {
        const std::vector<RenderDecal> sorted{
            {.sortOrder = -1, .age = 1.0f, .entity = 9},
            {.entity = 4},
            {.entity = 8},
            {.age = 30.0f, .entity = 7},
            {.age = 2.0f, .entity = 1},
            {.age = 2.0f, .entity = 3},
            {.age = 0.5f, .entity = 2},
            {.sortOrder = 1, .entity = 5}
        };

        std::vector<RenderDecal> mixed = sorted;
        std::mt19937 random(1);

        for(int i = 0; i < 20; ++i)
        {
            std::shuffle(mixed.begin(), mixed.end(), random);
            std::sort(mixed.begin(), mixed.end(), [](const RenderDecal& left, const RenderDecal& right) { return left.isBelow(right); });

            for(size_t place = 0; place < sorted.size(); ++place)
                CHECK(mixed[place].entity == sorted[place].entity);
        }
    }

    TEST_CASE("Script materials: a name leads to the file, a missing or wrong one to no material")
    {
        const TestFolder folder;
        folder.write("decals/footprint.vlxmaterial", R"({"formatVersion": 1})");
        folder.write("decals/footprint.png", "no material");

        engine::assets::AssetDatabase database;
        REQUIRE(database.scan(folder.getPath()));
        const AssetId footprint = *database.findId(folder.getPath() / "decals" / "footprint.vlxmaterial");

        ScriptRegistry registry;
        registry.addMaterial("Footprint", "decals/footprint.vlxmaterial");
        registry.addMaterial("Picture", "decals/footprint.png");
        registry.addMaterial("Lost", "decals/lost.vlxmaterial");

        ScriptMaterials materials = ScriptMaterials::find(registry, database);
        CHECK(materials.getFiles().size() == 3);
        CHECK(materials.getIds() == std::vector{footprint});
        CHECK(materials.get("Footprint").asset == footprint);
        CHECK_FALSE(materials.get("Picture").asset.isValid());
        CHECK_FALSE(materials.get("Lost").asset.isValid());
        CHECK_FALSE(materials.get("Never added").asset.isValid());
        CHECK(materials.getIds() == std::vector{footprint});
    }

    TEST_CASE("Script materials: they leave together with the library that added them")
    {
        ScriptRegistry registry;
        engine::InputMap inputMap;
        engine::GameLibraries libraries(registry, inputMap);
        registry.addMaterial("Own", "own.vlxmaterial");

        REQUIRE(libraries.load(k_testGame));
        CHECK(registry.getMaterials().size() == 2);
        CHECK(registry.getMaterials().at("Footprint") == "decals/footprint.vlxmaterial");

        libraries.unload();
        CHECK(registry.getMaterials().size() == 1);
        CHECK(registry.getMaterials().contains("Own"));
    }
} //namespace vlx::tests

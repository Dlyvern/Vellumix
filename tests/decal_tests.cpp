#include "object_json.hpp"
#include "render_decal.hpp"

#include "engine/components/decal.hpp"
#include "engine/components/no_decals.hpp"
#include "engine/scene.hpp"

#include "vellumix/math/math.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace vlx::tests
{
    using engine::Entity;
    using engine::RenderDecal;
    using engine::Scene;
    using engine::assets::AssetId;
    using engine::assets::AssetReference;
    using engine::components::Decal;
    using engine::components::NoDecals;

    static nlohmann::json save(Entity entity)
    {
        const engine::AssetStore assets;
        const engine::assets::AssetDatabase database;
        return nlohmann::json::parse(engine::writeObject(entity, assets, database).dump());
    }

    static Entity load(const nlohmann::json& json, Scene& scene)
    {
        Entity loaded = scene.createEntity();
        engine::readObject(json, loaded, [](engine::Primitive) { return engine::MeshId{}; });
        return loaded;
    }

    static Decal saveAndLoad(const Decal& decal)
    {
        Scene scene("Test");
        Entity entity = scene.createEntity();
        entity.add<Decal>(decal);

        Entity loaded = load(save(entity), scene);
        REQUIRE(loaded.get<Decal>());
        return *loaded.get<Decal>();
    }

    static RenderDecal makeFlatDecal(float width, float fadeScreenSize)
    {
        const math::Mat4 box = Decal{.size = {width, width, 0.0f}}.getBox(math::Mat4(1.0f));
        return {.box = box, .bounds = math::transform(math::AABB{math::Vec3(-0.5f), math::Vec3(0.5f)}, box), .fadeScreenSize = fadeScreenSize};
    }

    static float findAngleShare(float fadeAngle, float surfaceAngle)
    {
        const math::Vec2 fade = RenderDecal{.fadeAngle = fadeAngle}.getAngleFade();
        return std::clamp(std::cos(math::radians(surfaceAngle)) * fade.x + fade.y, 0.0f, 1.0f);
    }

    TEST_CASE("Decal: it is saved with the scene, also without a material")
    {
        CHECK(saveAndLoad(Decal{}) == Decal{});
        CHECK_FALSE(saveAndLoad(Decal{}).hasMaterial());

        const Decal poster{.material = AssetReference{AssetId{7}, "walls/poster.vlxmaterial"}, .size = {0.6f, 0.9f, 0.2f}, .sortOrder = -3, .fadeAngle = 120.0f, .softEnds = 0.05f, .fadeScreenSize = 0.0f};
        CHECK(saveAndLoad(poster) == poster);
        CHECK(saveAndLoad(poster).hasMaterial());
    }

    TEST_CASE("Decal: a scene saved before the fades existed gets the usual ones")
    {
        Scene scene("Test");
        Entity entity = scene.createEntity();
        entity.add<Decal>(Decal{.sortOrder = 4, .fadeAngle = 180.0f, .softEnds = 1.0f, .fadeScreenSize = 0.5f});

        nlohmann::json json = save(entity);

        for(const char* key : {"fadeAngle", "softEnds", "fadeScreenSize"})
            REQUIRE(json.at("decal").erase(key) == 1);

        Entity loaded = load(json, scene);
        REQUIRE(loaded.get<Decal>());
        CHECK(*loaded.get<Decal>() == Decal{.sortOrder = 4});
    }

    TEST_CASE("Decal: an object that receives no decals stays so after saving")
    {
        Scene scene("Test");
        Entity pipe = scene.createEntity();
        CHECK_FALSE(load(save(pipe), scene).get<NoDecals>());

        pipe.add<NoDecals>();
        CHECK(load(save(pipe), scene).get<NoDecals>());
    }

    TEST_CASE("Decal: surfaces turned away from it get less of the picture")
    {
        CHECK(findAngleShare(75.0f, 0.0f) == 1.0f);
        CHECK(findAngleShare(75.0f, 54.0f) == 1.0f);
        CHECK(findAngleShare(75.0f, 65.0f) > 0.0f);
        CHECK(findAngleShare(75.0f, 65.0f) < 1.0f);
        CHECK(findAngleShare(75.0f, 76.0f) == 0.0f);
        CHECK(findAngleShare(75.0f, 180.0f) == 0.0f);

        CHECK(findAngleShare(180.0f, 90.0f) == 1.0f);
        CHECK(findAngleShare(180.0f, 180.0f) == 1.0f);

        CHECK(findAngleShare(0.0f, 0.0f) == 1.0f);
        CHECK(findAngleShare(0.0f, 2.0f) == 0.0f);
    }

    TEST_CASE("Decal: it fades out when it looks small")
    {
        const math::Mat4 projection = math::perspective(math::radians(90.0f), 1.0f, 0.1f, 1000.0f);
        const auto getStrength = [&projection](const RenderDecal& decal, float distance) { return decal.getStrength(projection, math::Vec3(0.0f, 0.0f, distance)); };
        const RenderDecal decal = makeFlatDecal(1.0f, 0.01f);

        CHECK(getStrength(decal, 0.0f) == 1.0f);
        CHECK(getStrength(decal, 24.0f) == 1.0f);
        CHECK(getStrength(decal, 33.3333f) == doctest::Approx(0.5f).epsilon(0.01));
        CHECK(getStrength(decal, 51.0f) == 0.0f);

        CHECK(getStrength(makeFlatDecal(2.0f, 0.01f), 49.0f) == 1.0f);
        CHECK(getStrength(makeFlatDecal(1.0f, 0.0f), 900.0f) == 1.0f);
    }

    TEST_CASE("Decal: its box has the size from the component and follows the entity")
    {
        math::Mat4 world = math::translate(math::Mat4(1.0f), math::Vec3(10.0f, 2.0f, 0.0f));
        world = math::rotate(world, math::radians(90.0f), math::Vec3(0.0f, 1.0f, 0.0f));
        world = math::scale(world, math::Vec3(2.0f));

        const math::Mat4 box = Decal{.size = {1.0f, 3.0f, 0.5f}}.getBox(world);
        const auto check = [&box](const math::Vec3& place, const math::Vec3& expected)
        {
            const math::Vec3 found(box * math::Vec4(place, 1.0f));
            CAPTURE(found.x);
            CAPTURE(found.y);
            CAPTURE(found.z);
            CHECK(math::length(found - expected) < 0.0001f);
        };

        check({0.0f, 0.0f, 0.0f}, {10.0f, 2.0f, 0.0f});
        check({0.5f, 0.0f, 0.0f}, {10.0f, 2.0f, -1.0f});
        check({0.0f, 0.5f, 0.0f}, {10.0f, 5.0f, 0.0f});
        check({0.0f, 0.0f, -0.5f}, {9.5f, 2.0f, 0.0f});
    }
} //namespace vlx::tests

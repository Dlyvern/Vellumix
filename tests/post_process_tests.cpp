#include "object_json.hpp"
#include "post_process_blend.hpp"

#include "engine/components/post_process_volume.hpp"
#include "engine/post_process_box.hpp"
#include "engine/scene.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

namespace vlx::tests
{
    using engine::ColorGradingSettings;
    using engine::Entity;
    using engine::PostProcessBox;
    using engine::Scene;
    using engine::components::PostProcessVolume;

    static Entity addVolume(Scene& scene, const math::Vec3& position, const PostProcessVolume& volume)
    {
        Entity entity = scene.createEntity();
        entity.transform().position = position;
        entity.add<PostProcessVolume>(volume);
        return entity;
    }

    static PostProcessVolume makeWarm(const math::Vec3& size, float temperature)
    {
        PostProcessVolume volume;
        volume.size = size;
        volume.fadeDistance = 2.0f;
        volume.temperature = temperature;
        return volume;
    }

    TEST_CASE("Post process volume: a scene without one shows the settings")
    {
        Scene scene("Test");
        const ColorGradingSettings settings{.temperature = 5000.0f, .tint = 0.1f, .contrast = 1.2f, .saturation = 0.9f};

        CHECK(engine::blendColorGrading(scene, {1.0f, 2.0f, 3.0f}, settings) == settings);
    }

    TEST_CASE("Post process volume: only the ticked values change, the others come from the settings")
    {
        Scene scene("Test");
        PostProcessVolume volume = makeWarm({10.0f, 4.0f, 6.0f}, 9000.0f);
        volume.contrast.value = 2.0f;
        addVolume(scene, {100.0f, 0.0f, 0.0f}, volume);

        const ColorGradingSettings settings{.temperature = 5000.0f, .tint = 0.1f, .contrast = 1.2f, .saturation = 0.9f};
        const ColorGradingSettings inside = engine::blendColorGrading(scene, {104.9f, 1.9f, -2.9f}, settings);

        CHECK(inside.temperature == 9000.0f);
        CHECK(inside.tint == settings.tint);
        CHECK(inside.contrast == settings.contrast);
        CHECK(inside.saturation == settings.saturation);
        CHECK(engine::blendColorGrading(scene, {107.1f, 0.0f, 0.0f}, settings) == settings);
    }

    TEST_CASE("Post process volume: shadows, midtones and highlights have their own ticks and fade too")
    {
        Scene scene("Test");
        PostProcessVolume volume;
        volume.size = math::Vec3(4.0f);
        volume.fadeDistance = 2.0f;
        volume.shadows.color = math::Vec3(0.2f, 0.4f, 1.0f);
        volume.highlights.brightness = 1.5f;
        volume.highlights.saturation.value = 0.0f;
        addVolume(scene, {}, volume);

        ColorGradingSettings settings;
        settings.midtones.brightness = 0.9f;
        settings.highlights.saturation = 1.2f;

        const ColorGradingSettings inside = engine::blendColorGrading(scene, {}, settings);
        CHECK(inside.shadows.color == math::Vec3(0.2f, 0.4f, 1.0f));
        CHECK(inside.shadows.brightness == 1.0f);
        CHECK(inside.midtones == settings.midtones);
        CHECK(inside.highlights.brightness == 1.5f);
        CHECK(inside.highlights.saturation == 1.2f);

        const ColorGradingSettings halfway = engine::blendColorGrading(scene, {3.0f, 0.0f, 0.0f}, settings);
        CHECK(halfway.shadows.color.r == doctest::Approx(0.6f));
        CHECK(halfway.shadows.color.b == doctest::Approx(1.0f));
        CHECK(halfway.highlights.brightness == doctest::Approx(1.25f));
        CHECK(engine::blendColorGrading(scene, {5.0f, 0.0f, 0.0f}, settings) == settings);
    }

    TEST_CASE("Post process volume: the mood fades in without a jump on the way to the box")
    {
        Scene scene("Test");
        addVolume(scene, {}, makeWarm(math::Vec3(4.0f), 8500.0f));

        float last = engine::blendColorGrading(scene, {5.0f, 0.0f, 0.0f}, {}).temperature;
        CHECK(last == 6500.0f);

        for(float x = 5.0f; x > 1.0f; x -= 0.05f)
        {
            CAPTURE(x);
            const float temperature = engine::blendColorGrading(scene, {x, 0.0f, 0.0f}, {}).temperature;

            CHECK(temperature >= last);
            CHECK(temperature - last < 100.0f);
            last = temperature;
        }

        CHECK(last == 8500.0f);
        CHECK(engine::blendColorGrading(scene, {3.0f, 0.0f, 0.0f}, {}).temperature == doctest::Approx(7500.0f));
    }

    TEST_CASE("Post process volume: without a fade distance the mood starts at the edge of the box")
    {
        Scene scene("Test");
        PostProcessVolume volume = makeWarm(math::Vec3(4.0f), 8500.0f);
        volume.fadeDistance = 0.0f;
        addVolume(scene, {}, volume);

        CHECK(engine::blendColorGrading(scene, {1.99f, 0.0f, 0.0f}, {}).temperature == 8500.0f);
        CHECK(engine::blendColorGrading(scene, {2.01f, 0.0f, 0.0f}, {}).temperature == 6500.0f);
    }

    TEST_CASE("Post process volume: the box turns, grows and moves with its entity and its parent")
    {
        Scene scene("Test");
        Entity house = scene.createEntity();
        house.transform() = {{10.0f, 0.0f, 0.0f}, math::angleAxis(math::radians(90.0f), {0.0f, 1.0f, 0.0f}), math::Vec3(2.0f)};

        Entity entity = addVolume(scene, {}, makeWarm({8.0f, 2.0f, 2.0f}, 8500.0f));
        REQUIRE(entity.setParent(house));
        entity.transform() = {};

        const PostProcessBox box = PostProcessBox::make(entity, *entity.get<PostProcessVolume>());

        CHECK(box.getCubicMeters() == doctest::Approx(256.0f));
        CHECK(box.getDistance({10.0f, 0.0f, 7.9f}) == doctest::Approx(0.0f));
        CHECK(box.getDistance({10.0f, 0.0f, 9.0f}) == doctest::Approx(1.0f));
        CHECK(box.getDistance({13.0f, 0.0f, 0.0f}) == doctest::Approx(1.0f));
        CHECK(box.getDistance({10.0f, 3.0f, 0.0f}) == doctest::Approx(1.0f));
    }

    TEST_CASE("Post process volume: the higher priority wins, with the same one the smaller box")
    {
        for(const bool startsWithRoom : {true, false})
        {
            CAPTURE(startsWithRoom);

            Scene scene("Test");
            PostProcessVolume night;
            night.wholeScene = true;
            night.temperature = 4000.0f;
            night.saturation = 0.5f;

            const PostProcessVolume house = makeWarm(math::Vec3(20.0f), 7000.0f);
            const PostProcessVolume room = makeWarm(math::Vec3(4.0f), 9000.0f);

            if(startsWithRoom)
                addVolume(scene, {}, room);

            addVolume(scene, {500.0f, 0.0f, 0.0f}, night);
            Entity houseEntity = addVolume(scene, {}, house);

            if(!startsWithRoom)
                addVolume(scene, {}, room);

            CHECK(engine::blendColorGrading(scene, {}, {}).temperature == 9000.0f);
            CHECK(engine::blendColorGrading(scene, {}, {}).saturation == 0.5f);
            CHECK(engine::blendColorGrading(scene, {8.0f, 0.0f, 0.0f}, {}).temperature == 7000.0f);
            CHECK(engine::blendColorGrading(scene, {50.0f, 0.0f, 0.0f}, {}).temperature == 4000.0f);

            houseEntity.get<PostProcessVolume>()->priority = 1.0f;
            CHECK(engine::blendColorGrading(scene, {}, {}).temperature == 7000.0f);
        }
    }

    TEST_CASE("Post process volume: it is saved with the scene")
    {
        Scene scene("Test");
        PostProcessVolume volume = makeWarm({12.0f, 3.5f, 9.0f}, 8200.0f);
        volume.priority = 2.0f;
        volume.wholeScene = true;
        volume.tint = -0.25f;
        volume.saturation.value = 0.4f;
        volume.shadows.color = math::Vec3(0.25f, 0.5f, 0.75f);
        volume.midtones.brightness.value = 0.7f;
        volume.highlights.saturation = 1.3f;
        const Entity entity = addVolume(scene, {700.0f, 0.0f, 0.0f}, volume);

        const engine::AssetStore assets;
        const engine::assets::AssetDatabase database;
        const nlohmann::json json = nlohmann::json::parse(engine::writeObject(entity, assets, database).dump());

        Entity loaded = scene.createEntity();
        engine::readObject(json, loaded, [](engine::Primitive) { return engine::MeshId{}; });

        REQUIRE(loaded.get<PostProcessVolume>());
        CHECK(*loaded.get<PostProcessVolume>() == volume);
    }
} //namespace vlx::tests

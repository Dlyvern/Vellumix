#include "object_json.hpp"
#include "test_input.hpp"

#include "engine/components/life_span.hpp"
#include "engine/components/scripts.hpp"
#include "engine/input/input_map.hpp"
#include "engine/scene.hpp"
#include "engine/script/script.hpp"
#include "engine/script/script_registry.hpp"
#include "engine/simulation.hpp"
#include "engine/spawn_decal.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

namespace vlx::tests
{
    using engine::Entity;
    using engine::Scene;
    using engine::Simulation;
    using engine::components::LifeSpan;
    using engine::components::Scripts;

    static float findStrength(float age, const LifeSpan& life)
    {
        LifeSpan older = life;
        older.age = age;
        return older.getStrength();
    }

    TEST_CASE("Life span: a decal fades in, stays and fades out, but is full while nothing plays")
    {
        const LifeSpan life{.seconds = 10.0f, .fadeIn = 2.0f, .fadeOut = 4.0f};
        CHECK(findStrength(0.0f, life) == 1.0f);
        CHECK(findStrength(0.5f, life) == doctest::Approx(0.25f));
        CHECK(findStrength(2.0f, life) == 1.0f);
        CHECK(findStrength(6.0f, life) == 1.0f);
        CHECK(findStrength(9.0f, life) == doctest::Approx(0.25f));
        CHECK(findStrength(11.0f, life) == 0.0f);

        const LifeSpan forever{.seconds = 0.0f, .fadeIn = 0.0f, .fadeOut = 4.0f, .age = 500.0f};
        CHECK(forever.getStrength() == 1.0f);
        CHECK_FALSE(forever.isOver());
        CHECK(findStrength(0.1f, {.seconds = 1.0f, .fadeIn = 0.0f, .fadeOut = 0.0f}) == 1.0f);
    }

    TEST_CASE("Life span: it is saved with the scene, without the time that already passed")
    {
        Scene scene("Test");
        Entity entity = scene.createEntity();
        entity.add<LifeSpan>({.seconds = 3.0f, .fadeIn = 0.5f, .fadeOut = 0.25f, .age = 2.0f});

        const engine::AssetStore assets;
        const engine::assets::AssetDatabase database;
        const nlohmann::json json = nlohmann::json::parse(engine::writeObject(entity, assets, database).dump());

        Entity loaded = scene.createEntity();
        engine::readObject(json, loaded, [](engine::Primitive) { return engine::MeshId{}; });
        REQUIRE(loaded.get<LifeSpan>());
        CHECK(*loaded.get<LifeSpan>() == LifeSpan{.seconds = 3.0f, .fadeIn = 0.5f, .fadeOut = 0.25f});
    }

    TEST_CASE("Life span: what is too old is deleted with its children while the game runs")
    {
        Scene scene("Test");
        const Entity stays = scene.createEntity();
        Entity forever = scene.createEntity();
        forever.add<LifeSpan>({.seconds = 0.0f});
        Entity leaves = scene.createEntity();
        leaves.add<LifeSpan>({.seconds = 0.15f});
        Entity child = scene.createEntity();
        child.setParent(leaves);

        const engine::script::ScriptRegistry registry;
        engine::InputMap inputMap;
        platform::TestInput input;
        Simulation simulation;
        simulation.start(scene, registry, inputMap);

        simulation.update(0.1f, input.get());
        CHECK(leaves.isValid());
        simulation.step(input.get());
        CHECK(leaves.get<LifeSpan>()->age == doctest::Approx(0.1f + Simulation::k_fixedStep));
        simulation.update(0.05f, input.get());
        CHECK_FALSE(leaves.isValid());
        CHECK_FALSE(child.isValid());

        leaves = scene.createEntity();
        leaves.add<LifeSpan>({.seconds = Simulation::k_fixedStep * 0.5f});
        simulation.step(input.get());
        CHECK_FALSE(leaves.isValid());

        for(int i = 0; i < 100; ++i)
            simulation.update(0.1f, input.get());

        CHECK(stays.isValid());
        CHECK(forever.isValid());
    }

    TEST_CASE("Life span: decals from a script go one after the other, and all of them with their object")
    {
        class Stamp : public engine::script::Script
        {
        public:
            void onUpdate(float) override { engine::spawnDecalAttached(entity(), {.lifeSpan = 0.25f}); }
        };

        Scene scene("Test");
        Entity stamp = scene.createEntity();
        stamp.add<Scripts>({{"Stamp"}});

        engine::script::ScriptRegistry registry;
        registry.add<Stamp>("Stamp");

        engine::InputMap inputMap;
        platform::TestInput input;
        Simulation simulation;
        simulation.start(scene, registry, inputMap);

        const auto countDecals = [&scene]
        {
            int count = 0;
            scene.each<engine::components::Decal>([&count](Entity, const engine::components::Decal&) { ++count; });
            return count;
        };

        for(int i = 0; i < 50; ++i)
            simulation.update(0.1f, input.get());

        CHECK(countDecals() == 2);

        stamp.add<LifeSpan>({.seconds = 0.05f});
        simulation.update(0.1f, input.get());
        CHECK_FALSE(stamp.isValid());
        CHECK(countDecals() == 0);

        simulation.update(0.1f, input.get());
        CHECK(countDecals() == 0);
    }
} //namespace vlx::tests

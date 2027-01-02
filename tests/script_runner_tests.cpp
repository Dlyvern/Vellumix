#include "test_input.hpp"

#include "engine/components/name.hpp"
#include "engine/components/scripts.hpp"
#include "engine/input/input_map.hpp"
#include "engine/scene.hpp"
#include "engine/script/script.hpp"
#include "engine/script/script_registry.hpp"
#include "engine/simulation.hpp"

#include <doctest/doctest.h>

namespace vlx::tests
{
    using engine::Entity;
    using engine::Scene;
    using engine::components::Scripts;

    TEST_CASE("Scripts: an object that comes while the game runs starts its scripts once")
    {
        class Count : public engine::script::Script
        {
        public:
            void onStart() override { entity().transform().position.x += 1.0f; }
            void onUpdate(float) override { entity().transform().position.y += 1.0f; }
        };

        class CallHelper : public engine::script::Script
        {
        public:
            void onStart() override { scene().createEntity().add<Scripts>({{"Count"}}); }
        };

        Scene scene("Test");
        Entity first = scene.createEntity();
        first.add<Scripts>({{"Count"}});

        engine::script::ScriptRegistry registry;
        registry.add<Count>("Count");
        registry.add<CallHelper>("CallHelper");

        engine::InputMap inputMap;
        engine::Simulation simulation;
        simulation.start(scene, registry, inputMap);
        platform::TestInput input;

        const auto runFrame = [&] { simulation.update(0.001f, input.get()); };
        const auto getCounts = [](const Entity& entity) { return math::Vec2(entity.getTransform().position); };

        runFrame();
        CHECK(getCounts(first) == math::Vec2(1.0f, 1.0f));

        Entity later = scene.createEntity();
        later.add<Scripts>({{"Count"}});
        runFrame();
        CHECK(getCounts(first) == math::Vec2(1.0f, 2.0f));
        CHECK(getCounts(later) == math::Vec2(1.0f, 1.0f));

        later.add<engine::components::Name>({"Later"});
        later.setParent(first);
        later.transform().position = math::Vec3(0.0f);
        runFrame();
        CHECK(getCounts(later) == math::Vec2(0.0f, 1.0f));

        for(int i = 0; i < 20; ++i)
        {
            later.destroy();
            later = scene.createEntity();
            later.add<Scripts>({{"Count"}});
            runFrame();
            CHECK(getCounts(later) == math::Vec2(1.0f, 1.0f));
        }

        later.get<Scripts>()->names = {"CallHelper"};
        scene.createEntity().add<Scripts>({{"CallHelper"}});
        runFrame();
        runFrame();

        int startedCount = 0;
        scene.each<Scripts>([&](Entity entity, const Scripts&) { startedCount += entity.getTransform().position.x == 1.0f ? 1 : 0; });
        CHECK(startedCount == 3);
    }
} //namespace vlx::tests

#include "test_input.hpp"

#include "engine/components/scripts.hpp"
#include "engine/input/input_map.hpp"
#include "engine/scene.hpp"
#include "engine/script/script.hpp"
#include "engine/script/script_registry.hpp"
#include "engine/simulation.hpp"

#include <doctest/doctest.h>

#include <cmath>

namespace vlx::tests
{
    using engine::Entity;
    using engine::Scene;
    using engine::components::Scripts;
    using platform::Key;

    TEST_CASE("Input: one key press counts once in onUpdate and once in onFixedUpdate at any frame rate")
    {
        class CountJumps : public engine::script::Script
        {
        public:
            void onStart() override { m_jump = input().findButton("Jump"); }
            void onUpdate(float) override { entity().transform().position.x += input().wasPressed(m_jump) ? 1.0f : 0.0f; }
            void onFixedUpdate(float) override { entity().transform().position.y += input().wasPressed(m_jump) ? 1.0f : 0.0f; }

        private:
            engine::ButtonAction m_jump;
        };

        constexpr int k_presses = 5;
        constexpr float k_pause = 0.1f;

        for(const float framesPerSecond : {30.0f, 60.0f, 144.0f, 1000.0f})
        {
            for(const bool releasesInSameFrame : {false, true})
            {
                CAPTURE(framesPerSecond);
                CAPTURE(releasesInSameFrame);

                Scene scene("Test");
                Entity player = scene.createEntity();
                player.add<Scripts>({{"CountJumps"}});

                engine::script::ScriptRegistry registry;
                registry.add<CountJumps>("CountJumps");

                engine::InputMap inputMap;
                inputMap.addButton("Jump").bind(Key::Space);

                engine::Simulation simulation;
                simulation.start(scene, registry, inputMap);

                platform::TestInput input;
                const int pauseFrames = static_cast<int>(std::ceil(k_pause * framesPerSecond));

                const auto runFrames = [&](int count)
                {
                    for(int i = 0; i < count; ++i)
                    {
                        simulation.update(1.0f / framesPerSecond, input.get());
                        input.beginFrame();
                    }
                };

                runFrames(pauseFrames);

                for(int i = 0; i < k_presses; ++i)
                {
                    input.press(Key::Space);

                    if(!releasesInSameFrame)
                        runFrames(pauseFrames);

                    input.release(Key::Space);
                    runFrames(pauseFrames);
                }

                CHECK(player.getTransform().position.x == k_presses);
                CHECK(player.getTransform().position.y == k_presses);
            }
        }
    }

    TEST_CASE("Input: walking diagonally or with keys and stick together is not faster")
    {
        class ShowMove : public engine::script::Script
        {
        public:
            void onStart() override { m_move = input().findAxis2D("Move"); }
            void onUpdate(float) override { entity().transform().position = math::Vec3(input().get(m_move), 0.0f); }

        private:
            engine::Axis2DAction m_move;
        };

        Scene scene("Test");
        Entity player = scene.createEntity();
        player.add<Scripts>({{"ShowMove"}});

        engine::script::ScriptRegistry registry;
        registry.add<ShowMove>("ShowMove");

        engine::InputMap inputMap;
        engine::Axis2DAction move = inputMap.addAxis2D("Move");
        move.bind(engine::Keys2D{.up = Key::W, .down = Key::S, .left = Key::A, .right = Key::D});
        move.bind(engine::Stick::Left).deadzone(0.15f);

        engine::Simulation simulation;
        simulation.start(scene, registry, inputMap);
        platform::TestInput input;

        const auto readMove = [&]
        {
            simulation.update(1.0f / 60.0f, input.get());
            input.beginFrame();
            return player.getTransform().position;
        };

        CHECK(readMove() == math::Vec3(0.0f));

        input.press(Key::W);
        CHECK(math::length(readMove() - math::Vec3(0.0f, 1.0f, 0.0f)) < 0.0001f);

        input.press(Key::D);
        const math::Vec3 diagonal = math::normalize(math::Vec3(1.0f, 1.0f, 0.0f));
        CHECK(math::length(readMove() - diagonal) < 0.0001f);

        input.moveLeftStick({1.0f, 1.0f});
        CHECK(math::length(readMove() - diagonal) < 0.0001f);

        input.release(Key::D);
        input.moveLeftStick({0.0f, 1.0f});
        CHECK(math::length(readMove() - math::Vec3(0.0f, 1.0f, 0.0f)) < 0.0001f);

        input.release(Key::W);
        CHECK(math::length(readMove() - math::Vec3(0.0f, 1.0f, 0.0f)) < 0.0001f);

        input.moveLeftStick({0.0f, 0.1f});
        CHECK(readMove() == math::Vec3(0.0f));
    }
} //namespace vlx::tests

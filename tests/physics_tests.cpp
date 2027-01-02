#include "engine/components/physics.hpp"
#include "engine/physics_runner.hpp"
#include "engine/scene.hpp"

#include "vellumix/physics/world.hpp"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

namespace vlx::tests
{
    using engine::Entity;
    using engine::Scene;
    using engine::components::BoxCollider;
    using engine::components::RigidBody;

    constexpr float k_step = 1.0f / 60.0f;

    TEST_CASE("Physics: a box falls and rests on the floor")
    {
        Scene scene("Test");
        Entity floor = scene.createEntity();
        floor.transform().position.y = -0.5f;
        floor.add<BoxCollider>({.size = {20.0f, 1.0f, 20.0f}});

        Entity box = scene.createEntity();
        box.transform().position.y = 4.0f;
        box.transform().scale = math::Vec3(2.0f);
        box.add<BoxCollider>({});
        box.add<RigidBody>({});

        engine::PhysicsRunner physics;
        physics.start(scene);

        for(int i = 0; i < 30; ++i)
            physics.step(k_step);

        CHECK(box.getTransform().position.y < 3.5f);
        CHECK(box.getTransform().position.y > 1.5f);

        for(int i = 0; i < 270; ++i)
            physics.step(k_step);

        const math::Vec3 position = box.getTransform().position;
        CHECK(std::abs(position.x) < 0.01f);
        CHECK(std::abs(position.y - 1.0f) < 0.01f);
        CHECK(std::abs(position.z) < 0.01f);
        CHECK(box.getTransform().scale == math::Vec3(2.0f));
        CHECK(floor.getTransform().position.y == -0.5f);
    }

    TEST_CASE("Physics: a sleeping box falls when its floor is deleted")
    {
        SUBCASE("In a physics world")
        {
            const std::unique_ptr<physics::World> world = physics::World::create();
            REQUIRE(world);

            physics::BodyDesc floorDesc;
            floorDesc.shapes = {{.geometry = physics::Box{{20.0f, 1.0f, 20.0f}}}};
            floorDesc.position.y = -0.5f;
            physics::Body floor = world->createBody(floorDesc);

            physics::BodyDesc boxDesc;
            boxDesc.type = physics::BodyType::Dynamic;
            boxDesc.shapes = {{.geometry = physics::Box{}}};
            boxDesc.position.y = 0.6f;
            const physics::Body box = world->createBody(boxDesc);

            for(int i = 0; i < 300; ++i)
                world->step(k_step);

            REQUIRE_FALSE(box.isAwake());

            floor.destroy();

            for(int i = 0; i < 60; ++i)
                world->step(k_step);

            CHECK(box.getPosition().y < -1.0f);
        }

        SUBCASE("In a scene")
        {
            Scene scene("Test");
            Entity floor = scene.createEntity();
            floor.transform().position.y = -0.5f;
            floor.add<BoxCollider>({.size = {20.0f, 1.0f, 20.0f}});

            Entity box = scene.createEntity();
            box.transform().position.y = 0.6f;
            box.add<BoxCollider>({});
            box.add<RigidBody>({});

            engine::PhysicsRunner physics;
            physics.start(scene);

            for(int i = 0; i < 300; ++i)
                physics.step(k_step);

            REQUIRE(std::abs(box.getTransform().position.y - 0.5f) < 0.01f);

            floor.destroy();

            for(int i = 0; i < 60; ++i)
                physics.step(k_step);

            CHECK(box.getTransform().position.y < -1.0f);
        }
    }

    class ChangingBodies
    {
    public:
        explicit ChangingBodies(uint32_t seed) : m_random(seed), m_scene("Test")
        {
            m_physics.start(m_scene);

            for(int i = 0; i < k_groups; ++i)
                m_groups.push_back(m_scene.createEntity());
        }

        void change()
        {
            const int cell = pick(k_cells);
            Entity& group = m_groups[pick(k_groups)];
            Entity& piece = m_pieces[cell];

            switch(piece.isValid() ? pick(8) : 0)
            {
                case 0: replace(piece, cell); break;
                case 1: piece.destroy(); break;
                case 2: piece.setParent(pick(3) == 0 ? Entity() : group); break;
                case 3: piece.transform().position.y = pickHeight(); break;
                case 4: piece.get<BoxCollider>()->size.y = 1.0f + static_cast<float>(pick(3)); break;
                case 5: group.transform().position.y = pickHeight(); break;
                case 6: switchBody(group); break;
                case 7: group.setParent(m_groups.front() == group ? Entity() : m_groups.front()); break;
            }
        }

        void step()
        {
            m_physics.step(k_step);
        }

        void checkAgainstNewStart()
        {
            for(int i = 0; i < 3; ++i)
                step();

            const std::unique_ptr<Scene> copy = m_scene.clone();
            engine::PhysicsRunner other;
            other.start(*copy);

            const std::vector<Entity> dropped = drop(m_scene);
            const std::vector<Entity> expected = drop(*copy);

            for(int i = 0; i < 240; ++i)
            {
                m_physics.step(k_step);
                other.step(k_step);
            }

            for(size_t i = 0; i < dropped.size(); ++i)
                CHECK(dropped[i].getTransform().position.y == doctest::Approx(expected[i].getTransform().position.y).epsilon(0.005));

            m_scene.destroy(dropped);
        }

    private:
        static constexpr int k_cells = 16;
        static constexpr int k_groups = 4;

        int pick(int count)
        {
            return std::uniform_int_distribution(0, count - 1)(m_random);
        }

        float pickHeight()
        {
            return static_cast<float>(pick(8));
        }

        void replace(Entity& piece, int cell)
        {
            piece.destroy();
            piece = m_scene.createEntity();
            piece.transform().position = {static_cast<float>(cell) * 4.0f, pickHeight(), 0.0f};
            piece.add<BoxCollider>({});
        }

        void switchBody(Entity group)
        {
            if(group.get<RigidBody>())
                group.remove<RigidBody>();
            else
                group.add<RigidBody>({.kinematic = true});
        }

        static std::vector<Entity> drop(Scene& scene)
        {
            std::vector<Entity> boxes;

            for(int cell = 0; cell < k_cells; ++cell)
            {
                Entity box = boxes.emplace_back(scene.createEntity());
                box.transform().position = {static_cast<float>(cell) * 4.0f, 30.0f, 0.0f};
                box.add<BoxCollider>({.size = math::Vec3(0.5f)});
                box.add<RigidBody>({});
            }

            return boxes;
        }

        std::mt19937 m_random;
        Scene m_scene;
        std::vector<Entity> m_groups;
        std::array<Entity, k_cells> m_pieces;
        engine::PhysicsRunner m_physics;
    };

    TEST_CASE("Physics: many changes while playing end in the same bodies as a new start")
    {
        for(uint32_t seed = 0; seed < 4; ++seed)
        {
            CAPTURE(seed);
            ChangingBodies bodies(seed);

            for(int round = 0; round < 3; ++round)
            {
                for(int i = 0; i < 120; ++i)
                {
                    bodies.change();

                    if(i % 3 == 0)
                        bodies.step();
                }

                bodies.checkAgainstNewStart();
            }
        }
    }

    TEST_CASE("Physics: objects that come and go far away do not disturb the others")
    {
        Scene scene("Test");
        Entity floor = scene.createEntity();
        floor.transform().position.y = -0.5f;
        floor.add<BoxCollider>({.size = {20.0f, 1.0f, 20.0f}});

        Entity resting = scene.createEntity();
        resting.transform().position.y = 0.5f;
        resting.add<BoxCollider>({});
        resting.add<RigidBody>({});

        Entity falling = scene.createEntity();
        falling.transform().position = {100.0f, 0.0f, 0.0f};
        falling.add<BoxCollider>({});
        falling.add<RigidBody>({.linearDamping = 0.0f});

        engine::PhysicsRunner physics;
        physics.start(scene);
        std::vector<Entity> visitors;

        for(int i = 0; i < 120; ++i)
        {
            scene.destroy(visitors);
            visitors.clear();

            for(int k = 0; k < 20; ++k)
            {
                Entity visitor = visitors.emplace_back(scene.createEntity());
                visitor.transform().position = {1000.0f + static_cast<float>(k) * 3.0f, 0.0f, 0.0f};
                visitor.add<BoxCollider>({});

                if(k % 4 == 0)
                    visitor.add<RigidBody>({});
            }

            physics.step(k_step);
        }

        CHECK(resting.getTransform().position.y == doctest::Approx(0.5f).epsilon(0.02));
        CHECK(falling.getTransform().position.y == doctest::Approx(-0.5f * 9.81f * 4.0f).epsilon(0.02));
        CHECK(visitors[0].getTransform().position.y < 0.0f);
        CHECK(visitors[1].getTransform().position.y == 0.0f);
    }

    TEST_CASE("Physics: bodies keep their speed when something else about them changes")
    {
        Scene scene("Test");
        Entity group = scene.createEntity();
        Entity box = scene.createEntity();
        box.setParent(group);
        box.add<BoxCollider>({});
        box.add<RigidBody>({.linearDamping = 0.0f});

        Entity rider = scene.createEntity();
        rider.setParent(box);
        rider.transform().position = {50.0f, 0.0f, 0.0f};
        rider.add<BoxCollider>({});
        rider.add<RigidBody>({.linearDamping = 0.0f});

        engine::PhysicsRunner physics;
        physics.start(scene);

        for(int i = 0; i < 120; ++i)
        {
            if(i == 30)
                box.get<BoxCollider>()->size = math::Vec3(2.0f);

            if(i == 60)
                rider.setParent(group);

            if(i == 90)
                box.setParent({});

            physics.step(k_step);
        }

        CHECK(box.getWorldPosition().y == doctest::Approx(-0.5f * 9.81f * 4.0f).epsilon(0.02));
        CHECK(rider.getWorldPosition().y == doctest::Approx(-0.5f * 9.81f * 4.0f).epsilon(0.02));
    }
} //namespace vlx::tests

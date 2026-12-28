#include "engine/components/physics.hpp"
#include "engine/physics_runner.hpp"
#include "engine/scene.hpp"

#include "vellumix/physics/world.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <memory>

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
} //namespace vlx::tests

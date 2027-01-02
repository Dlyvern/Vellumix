#include "object_json.hpp"
#include "played_scene.hpp"

#include "vellumix/core/log_receiver.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using engine::GameBody;

    TEST_CASE("Physics for scripts: an object that a script changes in every picture keeps its speed")
    {
        PlayedScene game;
        Entity falling = game.addBox(game.scene, {0.0f, 100.0f, 0.0f}, {});
        Entity changed = game.addBox(game.scene, {5.0f, 100.0f, 0.0f}, {});
        float turnSpeed = 0.0f;
        Actor::Functions functions;

        const auto turn = [](Actor& actor)
        {
            math::Quat& rotation = actor.entity().transform().rotation;
            rotation = math::normalize(rotation * math::angleAxis(PlayedScene::k_frame, math::Vec3(0.0f, 1.0f, 0.0f)));
        };

        SUBCASE("It is turned")
        {
            functions.onUpdate = turn;
            turnSpeed = 1.0f;
        }

        SUBCASE("It is turned in a group that is turned and scaled")
        {
            Entity group = game.scene.createEntity();
            group.transform().rotation = math::angleAxis(0.5f, math::Vec3(0.0f, 1.0f, 0.0f));
            group.transform().scale = math::Vec3(2.0f);
            falling.setParent(group);
            changed.setParent(group);
            functions.onUpdate = turn;
            turnSpeed = 1.0f;
        }

        SUBCASE("It is scaled")
        {
            functions.onUpdate = [](Actor& actor) { actor.entity().transform().scale *= 1.001f; };
        }

        SUBCASE("It gets another mass")
        {
            functions.onUpdate = [](Actor& actor)
            {
                actor.entity().get<RigidBody>()->mass += 0.01f;
                actor.body().addForce(math::Vec3(0.0f));
            };
        }

        game.start(changed, functions);
        float largestGap = 0.0f;

        for(int i = 0; i < 144; ++i)
        {
            game.runFrame();
            largestGap = std::max(largestGap, std::abs(falling.getWorldPosition().y - changed.getWorldPosition().y));
        }

        CHECK(falling.getWorldPosition().y < 96.0f);
        CHECK(largestGap < 0.001f);
        CHECK(glm::angle(changed.getWorldRotation()) == doctest::Approx(turnSpeed).epsilon(0.01));
    }

    TEST_CASE("Physics for scripts: a script pushes its own object and others")
    {
        PlayedScene game;
        Entity own = game.addBox(game.scene, {0.0f, 0.0f, 0.0f});
        Entity other = game.addBox(game.scene, {0.0f, 0.0f, 10.0f});
        Entity driven = game.addBox(game.scene, {0.0f, 0.0f, 20.0f});
        Entity part = game.scene.createEntity();
        part.setParent(other);
        GameBody kept;

        game.start(own, {
            .onStart = [&](Actor& actor)
            {
                actor.body().addImpulse({2.0f, 0.0f, 0.0f});
                kept = actor.physics().findBody(part);
                kept.setLinearVelocity({0.0f, 3.0f, 0.0f});
                kept.setAngularVelocity({0.0f, 1.0f, 0.0f});
            },
            .onFixedUpdate = [&](Actor& actor) { actor.physics().findBody(driven).addForce({0.0f, 4.0f, 0.0f}); }
        });

        game.run(1.0f);
        CHECK(isNear(own.getWorldPosition(), {1.0f, 0.0f, 0.0f}));
        CHECK(isNear(other.getWorldPosition(), {0.0f, 3.0f, 10.0f}, 0.1f));
        CHECK(glm::angle(other.getWorldRotation()) == doctest::Approx(1.0f).epsilon(0.05));
        CHECK(isNear(driven.getWorldPosition(), {0.0f, 1.0f, 20.0f}));

        CHECK(kept.getEntity() == other);
        CHECK(isNear(kept.getLinearVelocity(), {0.0f, 3.0f, 0.0f}, 0.001f));
        game.stop();
        CHECK_FALSE(kept.isValid());
    }

    TEST_CASE("Physics for scripts: an object that was just made can be pushed at once")
    {
        PlayedScene game;
        Entity thrown;
        Entity gone;
        Entity stays;

        const auto throwOnce = [&](Actor& actor)
        {
            if(thrown.isValid())
                return;

            thrown = PlayedScene::addBox(actor.scene(), {0.0f, 50.0f, 0.0f});
            actor.physics().findBody(thrown).setLinearVelocity({5.0f, 0.0f, 0.0f});
            thrown.transform().position.y = 20.0f;
            thrown.transform().scale = math::Vec3(0.5f);

            gone = PlayedScene::addBox(actor.scene(), {0.0f, 0.0f, 30.0f});
            CHECK(actor.physics().findBody(gone).isValid());
            Entity(gone).destroy();
            CHECK_FALSE(actor.physics().findBody(gone).isValid());

            stays = PlayedScene::addBox(actor.scene(), {0.0f, 0.0f, 30.0f});
            CHECK(actor.physics().findBody(stays).isValid());
        };

        SUBCASE("Between two steps") { game.start(game.scene.createEntity(), {.onUpdate = throwOnce}); }
        SUBCASE("In a step") { game.start(game.scene.createEntity(), {.onFixedUpdate = throwOnce}); }

        game.run(1.0f);
        CHECK(isNear(thrown.getWorldPosition(), {5.0f, 20.0f, 0.0f}, 0.15f));
        CHECK(stays.getId().index == gone.getId().index);
        CHECK(stays.getWorldPosition() == math::Vec3(0.0f, 0.0f, 30.0f));
    }

    TEST_CASE("Physics for scripts: a kinematic object can not be pushed, but it can be let go and thrown at once")
    {
        PlayedScene game;
        RigidBody settings = PlayedScene::k_floating;
        settings.kinematic = true;
        Entity box = game.addBox(game.scene, math::Vec3(0.0f), settings);
        bool letGo = false;

        game.start(box, {.onUpdate = [&](Actor& actor)
        {
            if(letGo && std::exchange(actor.entity().get<RigidBody>()->kinematic, false))
                actor.body().addImpulse({2.0f, 0.0f, 0.0f});
            else if(!letGo)
                actor.body().setLinearVelocity({5.0f, 0.0f, 0.0f});
        }});

        game.run(0.5f);
        CHECK(box.getWorldPosition() == math::Vec3(0.0f));

        letGo = true;
        game.run(1.0f);
        CHECK(isNear(box.getWorldPosition(), {1.0f, 0.0f, 0.0f}));
    }

    TEST_CASE("Physics for scripts: Lock rotation keeps an object upright, and it is saved with the scene")
    {
        PlayedScene game;
        Entity floor = game.scene.createEntity();
        floor.transform().position.y = -0.5f;
        floor.add<BoxCollider>({.size = {100.0f, 1.0f, 100.0f}});

        Entity free = game.addBox(game.scene, {0.0f, 1.0f, 0.0f}, {}, {0.5f, 2.0f, 0.5f});
        Entity locked = game.addBox(game.scene, {0.0f, 1.0f, 10.0f}, {.lockRotation = true}, {0.5f, 2.0f, 0.5f});
        locked.transform().rotation = math::angleAxis(1.0f, math::Vec3(0.0f, 1.0f, 0.0f));

        game.start(locked, {.onStart = [&](Actor& actor)
        {
            for(const Entity& entity : {free, locked})
                actor.physics().findBody(entity).addImpulseAt({2.0f, 0.0f, 0.0f}, entity.getWorldPosition() + math::Vec3(0.0f, 1.0f, 0.0f));

            actor.body().setAngularVelocity(math::Vec3(3.0f));
        }});

        const auto getUp = [](const Entity& entity) { return (entity.getWorldRotation() * math::Vec3(0.0f, 1.0f, 0.0f)).y; };
        game.run(2.0f);
        CHECK(getUp(free) < 0.5f);
        CHECK(getUp(locked) > 0.999f);
        CHECK(glm::angle(locked.getWorldRotation()) == doctest::Approx(1.0f).epsilon(0.001));
        CHECK(locked.getWorldPosition().x > 0.1f);

        const engine::AssetStore assets;
        const engine::assets::AssetDatabase database;
        const nlohmann::json json = nlohmann::json::parse(engine::writeObject(locked, assets, database).dump());
        Entity loaded = game.scene.createEntity();
        engine::readObject(json, loaded, [](engine::Primitive) { return engine::MeshId{}; });
        REQUIRE(loaded.get<RigidBody>());
        CHECK(*loaded.get<RigidBody>() == RigidBody{.lockRotation = true});
    }

    TEST_CASE("Physics for scripts: a wrong push does nothing and warns once")
    {
        int warningCount = 0;
        const core::LogReceiver receiver([&](const core::LogMessage& message) { warningCount += message.level == core::LogLevel::Warn ? 1 : 0; });

        PlayedScene game;

        SUBCASE("Without a Rigid Body")
        {
            Entity wall = game.scene.createEntity();
            wall.add<BoxCollider>({});
            game.start(wall, {.onUpdate = [](Actor& actor) { actor.body().addImpulse({1.0f, 0.0f, 0.0f}); }});
            game.run(0.5f);
            CHECK(wall.getWorldPosition() == math::Vec3(0.0f));
        }

        SUBCASE("With a direction that has no length")
        {
            Entity box = game.addBox(game.scene, math::Vec3(0.0f));
            game.start(box, {.onUpdate = [](Actor& actor)
            {
                const math::Vec3 wrong = math::normalize(math::Vec3(0.0f));
                actor.body().addForce(wrong);
                actor.body().addImpulseAt(math::Vec3(0.0f), wrong);
                actor.body().setLinearVelocity(wrong);
            }});
            game.run(0.5f);
            CHECK(box.getWorldPosition() == math::Vec3(0.0f));
        }

        SUBCASE("With a ray or a search that has no direction or no place")
        {
            game.addBox(game.scene, {0.0f, 0.0f, -5.0f});
            game.start(game.scene.createEntity(), {.onUpdate = [](Actor& actor)
            {
                const math::Vec3 wrong = math::normalize(math::Vec3(0.0f));
                CHECK_FALSE(actor.physics().raycast({.direction = wrong}));
                CHECK_FALSE(actor.physics().raycast({.direction = math::Vec3(0.0f)}));
                CHECK_FALSE(actor.physics().raycast({.distance = wrong.x}));
                CHECK(actor.physics().findInSphere(wrong, 10.0f).empty());
                CHECK(actor.physics().raycast({.distance = std::numeric_limits<float>::infinity()}));
            }});
            game.run(0.5f);
        }

        CHECK(warningCount == 1);
    }

    TEST_CASE("Rays for scripts: a ray finds the nearest object, its part, the point, the normal and the distance")
    {
        PlayedScene game;
        const Entity ground = game.addWall(game.scene, {0.0f, -3.0f, 0.0f}, {100.0f, 1.0f, 100.0f});
        const Entity first = game.addBox(game.scene, {0.0f, 0.0f, -5.0f});
        const Entity second = game.addBox(game.scene, {0.0f, 0.0f, -10.0f});

        Entity crate = game.scene.createEntity();
        crate.transform().position = {10.0f, 0.0f, -5.0f};
        crate.add<RigidBody>(PlayedScene::k_floating);

        Entity ball = game.scene.createEntity();
        ball.setParent(crate);
        ball.transform().position = {0.0f, 2.0f, 0.0f};
        ball.add<SphereCollider>({.radius = 0.5f});

        Entity capsule = game.scene.createEntity();
        capsule.setParent(crate);
        capsule.transform().position = {3.0f, 0.0f, 0.0f};
        capsule.add<CapsuleCollider>({.radius = 0.5f, .height = 2.0f});

        const math::Vec3 forward(0.0f, 0.0f, -1.0f);
        int lookCount = 0;

        const auto look = [&](Actor& actor)
        {
            if(lookCount++ > 0)
                return;

            engine::GamePhysics& physics = actor.physics();

            const auto check = [&](const engine::Ray& ray, const Entity& entity, const Entity& part, const math::Vec3& point, const math::Vec3& normal, float distance)
            {
                const auto hit = physics.raycast(ray);
                REQUIRE(hit);
                CHECK(hit->entity == entity);
                CHECK(hit->part == part);
                CHECK(isNear(hit->point, point, 0.01f));
                CHECK(isNear(hit->normal, normal, 0.01f));
                CHECK(hit->distance == doctest::Approx(distance).epsilon(0.005));
            };

            check({.direction = forward * 20.0f}, first, first, {0.0f, 0.0f, -4.5f}, -forward, 4.5f);
            check({.direction = forward, .ignore = first}, second, second, {0.0f, 0.0f, -9.5f}, -forward, 9.5f);
            check({.direction = {0.0f, -1.0f, 0.0f}}, ground, ground, {0.0f, -2.5f, 0.0f}, {0.0f, 1.0f, 0.0f}, 2.5f);
            check({.from = {10.0f, 2.0f, 0.0f}, .direction = forward}, crate, ball, {10.0f, 2.0f, -4.5f}, -forward, 4.5f);
            check({.from = {13.0f, 0.5f, 0.0f}, .direction = forward}, crate, capsule, {13.0f, 0.5f, -4.5f}, -forward, 4.5f);
            CHECK_FALSE(physics.raycast({.direction = forward, .distance = 4.0f}));
            CHECK_FALSE(physics.raycast({.direction = {0.0f, 1.0f, 0.0f}}));
            CHECK_FALSE(physics.raycast({.from = {10.0f, 2.0f, 0.0f}, .direction = forward, .ignore = capsule}));

            check({.from = {0.0f, 0.0f, -5.0f}, .direction = forward}, second, second, {0.0f, 0.0f, -9.5f}, -forward, 4.5f);
            CHECK_FALSE(physics.raycast({.from = {10.0f, 2.0f, -5.0f}, .direction = forward}));
            CHECK_FALSE(physics.raycast({.from = {13.0f, 0.0f, -5.0f}, .direction = forward}));

            CHECK_FALSE(physics.raycast({.from = {0.9f, 0.0f, 0.0f}, .direction = forward}));
            const auto thick = physics.raycast({.from = {0.9f, 0.0f, 0.0f}, .direction = forward, .radius = 0.5f});
            REQUIRE(thick);
            CHECK(thick->entity == first);
            CHECK(isNear(thick->point, {0.5f, 0.0f, -4.5f}, 0.03f));
            CHECK(thick->distance == doctest::Approx(4.2f).epsilon(0.01));
            check({.from = {10.0f, 2.0f, 0.0f}, .direction = forward, .radius = 0.25f}, crate, ball, {10.0f, 2.0f, -4.5f}, -forward, 4.25f);
            CHECK_FALSE(physics.raycast({.from = {0.0f, -2.4f, 0.0f}, .direction = {0.0f, 0.0f, 1.0f}, .radius = 0.5f}));
        };

        SUBCASE("Before the first step") { game.start(game.scene.createEntity(), {.onStart = look}); }
        SUBCASE("In a step") { game.start(game.scene.createEntity(), {.onFixedUpdate = look}); }
        SUBCASE("Between two steps") { game.start(game.scene.createEntity(), {.onUpdate = look}); }

        game.run(0.1f);
        CHECK(lookCount > 0);
    }

    TEST_CASE("Rays for scripts: a deleted object is gone at once, a new one is there from the next step on")
    {
        PlayedScene game;
        Entity wall = game.addWall(game.scene, {0.0f, 0.0f, -5.0f});
        const Entity behind = game.addWall(game.scene, {0.0f, 0.0f, -10.0f});
        Entity made;
        int step = 0;

        game.start(game.scene.createEntity(), {.onFixedUpdate = [&](Actor& actor)
        {
            const auto look = [&]
            {
                const auto hit = actor.physics().raycast({});
                return hit ? hit->entity : Entity();
            };

            if(step == 0)
            {
                CHECK(look() == wall);
                wall.destroy();
                CHECK(look() == behind);
                made = game.addWall(actor.scene(), {0.0f, 0.0f, -3.0f});
            }
            else
            {
                CHECK(look() == made);
            }

            ++step;
        }});

        game.run(0.1f);
        CHECK(step > 2);
    }

    TEST_CASE("Rays for scripts: a search finds every object in a sphere once, the nearest first")
    {
        PlayedScene game;
        const Entity own = game.addBox(game.scene, {0.0f, 0.0f, 0.0f});
        const Entity box = game.addBox(game.scene, {4.0f, 0.0f, 0.0f});
        const Entity wall = game.addWall(game.scene, {0.0f, 2.0f, 0.0f});
        const Entity far = game.addBox(game.scene, {20.0f, 0.0f, 0.0f});

        Entity crate = game.scene.createEntity();
        crate.transform().position = {-3.0f, 0.0f, 0.0f};
        crate.add<RigidBody>(PlayedScene::k_floating);

        for(const float height : {-0.5f, 0.5f})
        {
            Entity part = game.scene.createEntity();
            part.setParent(crate);
            part.transform().position = {0.0f, height, 0.0f};
            part.add<BoxCollider>({});
        }

        game.start(own, {.onStart = [&](Actor& actor)
        {
            engine::GamePhysics& physics = actor.physics();
            CHECK(physics.findInSphere(math::Vec3(0.0f), 5.0f) == std::vector<Entity>{own, wall, crate, box});
            CHECK(physics.findInSphere(math::Vec3(0.0f), 0.0f).empty());
            CHECK(physics.findInSphere(math::Vec3(0.0f), -1.0f).empty());

            const std::vector<Entity> others = physics.findInSphere(math::Vec3(0.0f), 5.0f, actor.entity());
            CHECK(others == std::vector<Entity>{wall, crate, box});

            for(const Entity& entity : others)
                physics.findBody(entity).addImpulse(math::normalize(entity.getWorldPosition()) * 2.0f);
        }});

        game.run(1.0f);
        CHECK(isNear(box.getWorldPosition(), {5.0f, 0.0f, 0.0f}));
        CHECK(isNear(crate.getWorldPosition(), {-4.0f, 0.0f, 0.0f}));
        CHECK(wall.getWorldPosition() == math::Vec3(0.0f, 2.0f, 0.0f));
        CHECK(far.getWorldPosition() == math::Vec3(20.0f, 0.0f, 0.0f));
    }
} //namespace vlx::tests

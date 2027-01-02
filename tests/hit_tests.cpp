#include "heard_hits.hpp"
#include "object_json.hpp"
#include "played_scene.hpp"

#include "engine/touch_list.hpp"

#include "vellumix/physics/world.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <vector>

namespace vlx::tests
{
    using Kind = HeardHits::Kind;

    static Actor::Function throwObject(Entity thrown, const math::Vec3& velocity)
    {
        return [thrown, velocity](Actor& actor) { actor.physics().findBody(thrown).setLinearVelocity(velocity); };
    }

    TEST_CASE("Hits: both objects hear what they hit, where and how fast")
    {
        PlayedScene game;
        HeardHits heard;
        RigidBody body = PlayedScene::k_floating;
        float speed = 5.0f;

        SUBCASE("A normal object") {}

        SUBCASE("A very fast object")
        {
            body.continuousCollision = true;
            speed = 200.0f;
        }

        const Entity box = game.addBox(game.scene, {0.0f, 0.0f, 0.0f}, body);
        const Entity wall = game.addWall(game.scene, {0.0f, 0.0f, -3.0f}, {4.0f, 4.0f, 1.0f});
        game.addActor(wall);
        game.start(box, heard.listen({.onStart = [&](Actor& actor)
        {
            if(actor.entity() == box)
                actor.body().setLinearVelocity({0.0f, 0.0f, -speed});
        }}));

        game.run(1.0f);
        CHECK(heard.countAll() == 2);
        CHECK(heard.count(Kind::CollisionStart, box, wall) == 1);
        CHECK(heard.count(Kind::CollisionStart, wall, box) == 1);

        const Collision ofBox = heard.getHit(box);
        CHECK(ofBox.part == wall);
        CHECK(isNear(ofBox.point, {0.0f, 0.0f, -2.5f}, 0.1f));
        CHECK(isNear(ofBox.normal, {0.0f, 0.0f, 1.0f}, 0.01f));
        CHECK(ofBox.speed == doctest::Approx(speed).epsilon(0.01));

        const Collision ofWall = heard.getHit(wall);
        CHECK(ofWall.part == box);
        CHECK(isNear(ofWall.point, {0.0f, 0.0f, -2.5f}, 0.1f));
        CHECK(isNear(ofWall.normal, {0.0f, 0.0f, -1.0f}, 0.01f));
        CHECK(ofWall.speed == doctest::Approx(speed).epsilon(0.01));
    }

    TEST_CASE("Hits: a bounce has a start and an end")
    {
        PlayedScene game;
        HeardHits heard;
        const Entity box = game.addBox(game.scene, {0.0f, 0.0f, 0.0f});
        Entity wall = game.addWall(game.scene, {0.0f, 0.0f, -3.0f}, {4.0f, 4.0f, 1.0f});
        wall.get<BoxCollider>()->bounciness = 1.0f;
        game.start(wall, heard.listen({.onStart = throwObject(box, {0.0f, 0.0f, -5.0f})}));

        game.run(1.0f);
        CHECK(box.getWorldPosition().z > -1.5f);
        CHECK(heard.countAll() == 2);
        CHECK(heard.count(Kind::CollisionStart, wall, box) == 1);
        CHECK(heard.count(Kind::CollisionEnd, wall, box) == 1);
    }

    TEST_CASE("Hits: near things do not count until they really touch")
    {
        PlayedScene game;
        HeardHits heard;
        const Entity box = game.addBox(game.scene, {0.0f, 0.0f, 0.0f});

        SUBCASE("It flies past a wall")
        {
            const Entity wall = game.addWall(game.scene, {1.01f, 0.0f, -3.0f});
            game.start(wall, heard.listen({.onStart = throwObject(box, {0.0f, 0.0f, -5.0f})}));
            game.run(1.5f);
            CHECK(box.getWorldPosition().z < -7.0f);
            CHECK(heard.countAll() == 0);
        }

        SUBCASE("It stands beside another one and is pushed later")
        {
            const Entity other = game.addBox(game.scene, {1.015f, 0.0f, 0.0f});
            bool mustPush = false;

            game.start(box, heard.listen({.onFixedUpdate = [&](Actor& actor)
            {
                if(std::exchange(mustPush, false))
                    actor.body().setLinearVelocity({0.4f, 0.0f, 0.0f});
            }}));

            game.run(0.5f);
            CHECK(heard.countAll() == 0);
            mustPush = true;
            game.run(0.5f);
            CHECK(heard.count(Kind::CollisionStart, box, other) == 1);
            CHECK(heard.getHit(box).speed == doctest::Approx(0.4f).epsilon(0.02));
        }
    }

    TEST_CASE("Triggers: things fly through, and both hear who comes in and who leaves")
    {
        PlayedScene game;
        HeardHits heard;
        const Entity box = game.addBox(game.scene, {0.0f, 0.0f, 0.0f});
        Entity area = game.addArea(game.scene, {0.0f, 0.0f, -3.0f}, {4.0f, 4.0f, 1.0f});
        const Entity behind = game.addWall(game.scene, {0.0f, 0.0f, -20.0f});
        game.addActor(area);

        SUBCASE("The area stands still") {}
        SUBCASE("The area is moved by scripts") { area.add<RigidBody>({.kinematic = true}); }

        game.start(box, heard.listen({.onStart = [&](Actor& actor)
        {
            if(actor.entity() != box)
                return;

            actor.body().setLinearVelocity({0.0f, 0.0f, -5.0f});
            const auto ray = actor.physics().raycast({.ignore = box});
            REQUIRE(ray);
            CHECK(ray->entity == behind);
            CHECK(actor.physics().findInSphere({0.0f, 0.0f, -3.0f}, 1.0f).empty());
        }}));

        game.run(0.5f);
        CHECK(heard.countAll() == 2);
        CHECK(heard.count(Kind::TriggerEnter, box, area) == 1);
        CHECK(heard.count(Kind::TriggerEnter, area, box) == 1);

        game.run(1.0f);
        CHECK(isNear(box.getWorldPosition(), {0.0f, 0.0f, -7.5f}, 0.1f));
        CHECK(heard.countAll() == 4);
        CHECK(heard.count(Kind::TriggerLeave, box, area) == 1);
        CHECK(heard.count(Kind::TriggerLeave, area, box) == 1);
    }

    TEST_CASE("Triggers: they notice objects that are moved by scripts, but not walls and other triggers")
    {
        PlayedScene game;
        HeardHits heard;
        Entity carried = game.addBox(game.scene, {0.0f, 0.0f, 0.0f}, {.kinematic = true});
        const Entity area = game.addArea(game.scene, {0.0f, 0.0f, -3.0f});
        game.addWall(game.scene, {0.0f, 0.5f, -3.0f});
        game.addArea(game.scene, {0.5f, 0.0f, -3.0f}).add<RigidBody>({.kinematic = true});

        game.start(area, heard.listen({.onFixedUpdate = [&](Actor&) { carried.transform().position.z -= 0.1f; }}));
        game.run(0.6f);
        CHECK(heard.countAll() == 1);
        CHECK(heard.count(Kind::TriggerEnter, area, carried) == 1);
        game.run(0.6f);
        CHECK(heard.countAll() == 2);
        CHECK(heard.count(Kind::TriggerLeave, area, carried) == 1);
    }

    TEST_CASE("Triggers: an object carries its own area, and the script of the child hears it")
    {
        PlayedScene game;
        HeardHits heard;
        Entity walker = game.addBox(game.scene, {0.0f, 0.0f, 0.0f});
        const Entity box = game.addBox(game.scene, {3.0f, 0.0f, -10.0f});
        Entity ears = game.scene.createEntity();
        ears.setParent(walker);
        ears.transform().position = {1.0f, 0.0f, 0.0f};
        ears.add<SphereCollider>({.radius = 2.5f, .trigger = true});
        game.addActor(ears);
        bool pushes = true;

        SUBCASE("Physics moves it")
        {
            walker.get<RigidBody>()->kinematic = false;
        }

        SUBCASE("A script moves it")
        {
            walker.get<RigidBody>()->kinematic = true;
            pushes = false;
        }

        game.start(heard.listen({.onFixedUpdate = [&](Actor& actor)
        {
            if(pushes)
                actor.physics().findBody(walker).setLinearVelocity({0.0f, 0.0f, -10.0f});
            else
                walker.transform().position.z -= 10.0f / 60.0f;
        }}));

        game.run(1.0f);
        CHECK(heard.countAll() == 1);
        CHECK(heard.count(Kind::TriggerEnter, ears, box) == 1);
        game.run(1.0f);
        CHECK(isNear(walker.getWorldPosition(), {0.0f, 0.0f, -20.0f}, 0.3f));
        CHECK(walker.getWorldRotation().w == doctest::Approx(1.0f).epsilon(0.001));
        CHECK(box.getWorldPosition() == math::Vec3(3.0f, 0.0f, -10.0f));
        CHECK(heard.countAll() == 2);
        CHECK(heard.count(Kind::TriggerLeave, ears, box) == 1);
    }

    TEST_CASE("Hits: an object with several parts counts as one")
    {
        PlayedScene game;
        HeardHits heard;
        const Entity floor = game.addWall(game.scene, {0.0f, -0.5f, 0.0f}, {20.0f, 1.0f, 20.0f});
        Entity table = game.scene.createEntity();
        table.transform().position.y = 1.0f;
        table.add<RigidBody>({});
        std::vector<Entity> legs;

        for(const float side : {-1.0f, 0.0f, 1.0f})
        {
            Entity leg = legs.emplace_back(game.scene.createEntity());
            leg.setParent(table);
            leg.transform().position = {side, 0.0f, 0.0f};
            leg.add<BoxCollider>({.size = {0.2f, 1.0f, 0.2f}});
        }

        game.addActor(legs[1]);
        bool mustLift = false;

        game.start(floor, heard.listen({.onFixedUpdate = [&](Actor&)
        {
            if(mustLift)
                table.transform().position.y = 5.0f;
        }}));

        game.run(1.0f);
        CHECK(heard.countAll() == 2);
        CHECK(heard.count(Kind::CollisionStart, floor, table) == 1);
        CHECK(heard.count(Kind::CollisionStart, legs[1], floor) == 1);
        CHECK(std::ranges::count(legs, heard.getHit(floor).part) == 1);
        CHECK(heard.getHit(floor).speed == doctest::Approx(3.1f).epsilon(0.05));

        mustLift = true;
        game.run(0.2f);
        CHECK(heard.countAll() == 4);
        CHECK(heard.count(Kind::CollisionEnd, floor, table) == 1);
        CHECK(heard.count(Kind::CollisionEnd, legs[1], floor) == 1);
    }

    TEST_CASE("Hits: a resting object falls asleep without an end, and leaves when it is moved or deleted")
    {
        PlayedScene game;
        HeardHits heard;
        Entity floor = game.addWall(game.scene, {0.0f, -0.5f, 0.0f}, {20.0f, 1.0f, 20.0f});
        Entity area = game.addArea(game.scene, {0.0f, 1.0f, 0.0f}, math::Vec3(2.0f));
        Entity box = game.addBox(game.scene, {0.0f, 0.5f, 0.0f}, {});
        const Entity remembered = box;
        game.addActor(area);
        Actor::Function change;

        game.start(floor, heard.listen({.onFixedUpdate = [&](Actor& actor)
        {
            if(change)
                std::exchange(change, {})(actor);
        }}));

        game.run(4.0f);
        CHECK(heard.countAll() == 2);
        CHECK(heard.count(Kind::CollisionStart, floor, box) == 1);
        CHECK(heard.count(Kind::TriggerEnter, area, box) == 1);
        heard.forget();
        int collisionEnds = 1;
        int leaves = 1;

        SUBCASE("It is woken and stays")
        {
            change = [&](Actor& actor) { actor.physics().findBody(box).addImpulse({0.01f, 0.0f, 0.0f}); };
            collisionEnds = 0;
            leaves = 0;
        }

        SUBCASE("It is moved away") { change = [&](Actor&) { box.transform().position = {0.0f, 50.0f, 0.0f}; }; }
        SUBCASE("It is deleted") { change = [&](Actor&) { box.destroy(); }; }

        SUBCASE("The area is moved away")
        {
            change = [&](Actor&) { area.transform().position.x = 50.0f; };
            collisionEnds = 0;
        }

        SUBCASE("The area is a wall from now on")
        {
            change = [&](Actor&)
            {
                area.transform().position.y = 6.0f;
                area.get<BoxCollider>()->trigger = false;
            };
            collisionEnds = 0;
        }

        game.run(0.3f);
        CHECK(heard.count(Kind::CollisionEnd, floor, remembered) == collisionEnds);
        CHECK(heard.count(Kind::TriggerLeave, area, remembered) == leaves);
        CHECK(heard.countAll() == collisionEnds + leaves);
    }

    TEST_CASE("Hits: a sleeping body keeps its touches until it is gone")
    {
        constexpr float k_step = 1.0f / 60.0f;
        const auto world = physics::World::create();
        REQUIRE(world);
        world->createBody({.shapes = {{physics::Box{{20.0f, 1.0f, 20.0f}}}}, .position = {0.0f, -0.5f, 0.0f}});
        world->createBody({.shapes = {{physics::Box{math::Vec3(2.0f)}}}, .position = {0.0f, 1.0f, 0.0f}, .isTrigger = true});
        physics::Body box = world->createBody({.type = physics::BodyType::Dynamic, .shapes = {{physics::Box{}}}, .position = {0.0f, 0.5f, 0.0f}});
        size_t started = 0;
        size_t ended = 0;

        const auto run = [&](int steps)
        {
            for(int i = 0; i < steps; ++i)
            {
                world->step(k_step);
                started += world->getStartedTouches().size();
                ended += world->getEndedTouches().size();
            }
        };

        run(240);
        CHECK_FALSE(box.isAwake());
        CHECK(started == 2);
        CHECK(ended == 0);

        box.wake();
        run(10);
        CHECK(box.isAwake());
        CHECK(started == 2);
        CHECK(ended == 0);

        run(240);
        CHECK_FALSE(box.isAwake());

        SUBCASE("It is moved away") { box.setTransform({0.0f, 50.0f, 0.0f}, box.getRotation()); }
        SUBCASE("It is deleted") { box.destroy(); }

        run(10);
        CHECK(started == 2);
        CHECK(ended == 2);
    }

    TEST_CASE("Triggers: an area that appears around a sleeping object notices it")
    {
        PlayedScene game;
        HeardHits heard;
        game.addWall(game.scene, {0.0f, -0.5f, 0.0f}, {20.0f, 1.0f, 20.0f});
        const Entity box = game.addBox(game.scene, {0.0f, 0.5f, 0.0f}, {});
        Entity area;
        bool mustAppear = false;

        SUBCASE("It is new") {}
        SUBCASE("It is moved there") { area = game.addArea(game.scene, {10.0f, 5.0f, 0.0f}); }
        SUBCASE("It is moved there by a script") { area = game.addBox(game.scene, {10.0f, 5.0f, 0.0f}, {.kinematic = true}); }

        if(area.isValid())
        {
            area.get<BoxCollider>()->trigger = true;
            game.addActor(area);
        }

        game.start(game.scene.createEntity(), heard.listen({.onFixedUpdate = [&](Actor&)
        {
            if(!std::exchange(mustAppear, false))
                return;

            if(!area.isValid())
            {
                area = game.addArea(game.scene, math::Vec3(0.0f));
                game.addActor(area);
            }

            area.transform().position = {0.0f, 1.0f, 0.0f};
        }}));

        game.run(4.0f);
        CHECK(heard.countAll() == 0);
        mustAppear = true;
        game.run(0.2f);
        CHECK(heard.countAll() == 1);
        CHECK(heard.count(Kind::TriggerEnter, area, box) == 1);
    }

    TEST_CASE("Hits: changes of an object that stays where it is are not heard")
    {
        PlayedScene game;
        HeardHits heard;
        Entity floor = game.addWall(game.scene, {0.0f, -0.5f, 0.0f}, {20.0f, 1.0f, 20.0f});
        Entity box = game.addBox(game.scene, {0.0f, 0.5f, 0.0f}, {});
        int step = 0;

        game.start(floor, heard.listen({.onFixedUpdate = [&](Actor&)
        {
            ++step;
            box.get<RigidBody>()->mass = 1.0f + float(step % 7);

            if(step % 5 == 0)
                floor.get<BoxCollider>()->friction = 0.5f + 0.01f * float(step % 3);
        }}));

        game.run(3.0f);
        CHECK(heard.countAll() == 1);
        CHECK(heard.count(Kind::CollisionStart, floor, box) == 1);
    }

    TEST_CASE("Hits: a collider that becomes a trigger ends the hit and starts as an area")
    {
        PlayedScene game;
        HeardHits heard;
        Entity floor = game.addWall(game.scene, {0.0f, -0.5f, 0.0f}, {20.0f, 1.0f, 20.0f});
        const Entity box = game.addBox(game.scene, {0.0f, 0.5f, 0.0f}, {});
        bool mustChange = false;

        game.start(floor, heard.listen({.onFixedUpdate = [&](Actor&)
        {
            if(mustChange)
                floor.get<BoxCollider>()->trigger = true;
        }}));

        game.run(1.0f);
        mustChange = true;
        game.run(1.0f);
        CHECK(box.getWorldPosition().y < -2.0f);
        CHECK(heard.countAll() == 4);
        CHECK(heard.count(Kind::CollisionStart, floor, box) == 1);
        CHECK(heard.count(Kind::CollisionEnd, floor, box) == 1);
        CHECK(heard.count(Kind::TriggerEnter, floor, box) == 1);
        CHECK(heard.count(Kind::TriggerLeave, floor, box) == 1);
    }

    TEST_CASE("Hits: scripts delete and make objects in the middle of the news")
    {
        PlayedScene game;
        Entity box = game.addBox(game.scene, {0.0f, 0.0f, 0.0f});
        Entity wall = game.addWall(game.scene, {0.0f, 0.0f, -3.0f}, {4.0f, 4.0f, 1.0f});
        const Entity rememberedBox = box;
        int starts = 0;
        int ends = 0;
        Entity deleted;
        Actor::Functions functions;
        functions.onStart = throwObject(box, {0.0f, 0.0f, -5.0f});

        SUBCASE("The first of two scripts deletes what was hit")
        {
            wall.add<Scripts>({{"Actor", "Actor"}});
            deleted = box;
            functions.onCollisionStart = [&](Actor&, const Collision& hit)
            {
                ++starts;
                Entity other = hit.entity;
                other.destroy();
            };
        }

        SUBCASE("An object deletes itself")
        {
            box.add<Scripts>({{"Actor", "Actor"}});
            deleted = box;
            functions.onCollisionStart = [&](Actor& actor, const Collision&)
            {
                ++starts;
                Entity own = actor.entity();
                own.destroy();
                ++ends;
            };
        }

        functions.onCollisionEnd = [&](Actor&, Entity other)
        {
            ++ends;
            CHECK_FALSE(other.isValid());
            CHECK(other == rememberedBox);
        };

        game.start(std::move(functions));
        game.run(0.5f);
        CHECK_FALSE(deleted.isValid());
        CHECK(starts == 1);
        CHECK(ends == 1);
    }

    TEST_CASE("Hits: an object that a hit makes is started before it hears its own hits")
    {
        PlayedScene game;
        const Entity box = game.addBox(game.scene, {0.0f, 0.0f, 0.0f});
        const Entity wall = game.addWall(game.scene, {0.0f, 0.0f, -3.0f}, {4.0f, 4.0f, 1.0f});
        const Entity ground = game.addWall(game.scene, {10.0f, 0.0f, 0.0f});
        Entity piece;
        bool hasStarted = false;
        int hits = 0;

        game.start(wall, {
            .onStart = [&](Actor& actor)
            {
                if(actor.entity() == wall)
                    actor.physics().findBody(box).setLinearVelocity({0.0f, 0.0f, -5.0f});
                else
                    hasStarted = true;
            },
            .onCollisionStart = [&](Actor& actor, const Collision& hit)
            {
                if(actor.entity() == wall)
                {
                    piece = game.addBox(actor.scene(), {10.0f, 1.0f, 0.0f}, {});
                    game.addActor(piece);
                    return;
                }

                ++hits;
                CHECK(hasStarted);
                CHECK(actor.entity() == piece);
                CHECK(hit.entity == ground);
            }
        });

        game.run(1.0f);
        CHECK(piece.isValid());
        CHECK(hits == 1);
    }

    TEST_CASE("Hits: after Stop nothing is heard, and the next Play starts anew")
    {
        PlayedScene game;
        HeardHits heard;
        const Entity floor = game.addWall(game.scene, {0.0f, -0.5f, 0.0f}, {20.0f, 1.0f, 20.0f});
        const Entity box = game.addBox(game.scene, {0.0f, 0.5f, 0.0f}, {});

        game.start(floor, heard.listen());
        game.run(0.5f);
        game.stop();
        game.run(0.5f);
        CHECK(heard.countAll() == 1);

        game.start(heard.listen());
        game.run(0.5f);
        CHECK(heard.countAll() == 2);
        CHECK(heard.count(Kind::CollisionStart, floor, box) == 2);
    }

    TEST_CASE("Hits: touches of a lost physics world go on in the next one")
    {
        Scene scene("Test");
        const Entity floor = scene.createEntity();
        const Entity box = scene.createEntity();
        const Entity ball = scene.createEntity();
        engine::TouchList touches;

        const auto start = [&](uint32_t id, const Entity& other)
        {
            physics::Touch touch;
            touch.id = {id, 1};
            touches.start(touch, {floor, floor}, {other, other});
        };

        start(0, box);
        start(1, ball);
        CHECK(touches.getChanges().size() == 4);

        touches.forgetChanges();
        touches.loseAll();
        start(0, ball);
        touches.endLost();
        REQUIRE(touches.getChanges().size() == 2);
        CHECK(touches.getChanges()[0].listener == floor);
        CHECK(touches.getChanges()[0].hit.entity == box);
        CHECK(touches.getChanges()[0].hasEnded);

        touches.forgetChanges();
        touches.end({0, 1});
        CHECK(touches.getChanges().size() == 2);
    }

    TEST_CASE("Triggers: the tick box is saved with the scene")
    {
        Scene scene("Test");
        Entity area = scene.createEntity();
        area.add<BoxCollider>({.trigger = true});
        area.add<SphereCollider>({.trigger = true});
        area.add<CapsuleCollider>({.trigger = true});

        const engine::AssetStore assets;
        const engine::assets::AssetDatabase database;
        nlohmann::json json = nlohmann::json::parse(engine::writeObject(area, assets, database).dump());
        const auto load = [&]
        {
            Entity loaded = scene.createEntity();
            engine::readObject(json, loaded, [](engine::Primitive) { return engine::MeshId{}; });
            return loaded;
        };

        Entity loaded = load();
        CHECK(*loaded.get<BoxCollider>() == BoxCollider{.trigger = true});
        CHECK(*loaded.get<SphereCollider>() == SphereCollider{.trigger = true});
        CHECK(*loaded.get<CapsuleCollider>() == CapsuleCollider{.trigger = true});

        json["boxCollider"].erase("trigger");
        CHECK(*load().get<BoxCollider>() == BoxCollider{});
    }
} //namespace vlx::tests

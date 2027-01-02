#include "heard_hits.hpp"
#include "object_json.hpp"
#include "played_scene.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using Kind = HeardHits::Kind;

    class CharacterScene : public PlayedScene
    {
    public:
        explicit CharacterScene(const math::Vec3& position = math::Vec3(0.0f), const Character& settings = {}) : walker(addCharacter(scene, position, settings))
        {

        }

        static Entity addCharacter(Scene& scene, const math::Vec3& position, const Character& settings = {})
        {
            Entity character = scene.createEntity();
            character.transform().position = position;
            character.add<Character>(settings);
            return character;
        }

        Entity addFloor()
        {
            return addWall(scene, {0.0f, -0.5f, 0.0f}, {100.0f, 1.0f, 100.0f});
        }

        Entity addSlope(float degrees)
        {
            Entity slope = addWall(scene, {0.0f, 0.0f, 0.0f}, {100.0f, 1.0f, 100.0f});
            slope.transform().rotation = math::angleAxis(math::radians(degrees), math::Vec3(1.0f, 0.0f, 0.0f));
            slope.transform().position = slope.transform().rotation * math::Vec3(0.0f, -0.5f, 0.0f);
            return slope;
        }

        void play(Actor::Functions functions = {})
        {
            Actor::Function own = std::move(functions.onFixedUpdate);

            functions.onFixedUpdate = [this, own = std::move(own)](Actor& actor)
            {
                if(own)
                    own(actor);

                if(actor.entity() != walker)
                    return;

                actor.character().walk(walk);

                if(const float speed = std::exchange(jump, 0.0f); speed > 0.0f)
                    actor.character().jump(speed);

                if(auto change = std::exchange(next, {}))
                    change(actor);

                isOnGround = actor.character().isOnGround();
                velocity = actor.character().getVelocity();
                stepsInAir += isOnGround ? 0 : 1;
                highest = std::max(highest, walker.getWorldPosition().y);
            };

            start(walker, std::move(functions));
        }

        math::Vec3 getPosition() const
        {
            return walker.getWorldPosition();
        }

        Entity walker;
        math::Vec3 walk{0.0f};
        float jump{0.0f};
        Actor::Function next;

        bool isOnGround{false};
        math::Vec3 velocity{0.0f};
        int stepsInAir{0};
        float highest{-1000.0f};
    };

    TEST_CASE("Characters: one that stands does not move at all")
    {
        CharacterScene game;
        float height = 0.0f;
        float tolerance = 0.005f;

        SUBCASE("On a flat floor") { game.addFloor(); }

        SUBCASE("On a slope it can walk on")
        {
            game.addSlope(40.0f);
            tolerance = 0.1f;
        }

        SUBCASE("On a box")
        {
            game.addFloor();
            game.addBox(game.scene, {0.0f, 0.5f, 0.0f}, {.mass = 20.0f});
            game.walker.transform().position.y = 1.0f;
            height = 1.0f;
        }

        game.play();
        game.run(1.0f);
        const engine::components::Transform before = game.walker.getTransform();
        CHECK(isNear(before.position, {0.0f, height, 0.0f}, tolerance));
        CHECK(game.isOnGround);

        game.run(3.0f);
        CHECK(game.walker.getTransform() == before);
        CHECK(game.velocity == math::Vec3(0.0f));
    }

    TEST_CASE("Characters: one falls, lands and stays there")
    {
        CharacterScene game({0.0f, 5.0f, 0.0f});
        HeardHits heard;
        const Entity floor = game.addFloor();
        game.play(heard.listen());

        game.run(0.5f);
        CHECK(game.getPosition().y == doctest::Approx(5.0f - 0.5f * 9.81f * 0.25f).epsilon(0.03));
        CHECK_FALSE(game.isOnGround);
        CHECK(game.velocity.y == doctest::Approx(-4.9f).epsilon(0.1));

        game.run(1.5f);
        CHECK(isNear(game.getPosition(), math::Vec3(0.0f), 0.01f));
        CHECK(game.isOnGround);
        CHECK(heard.countAll() == 1);
        CHECK(heard.getHit(game.walker, floor).speed == doctest::Approx(9.8f).epsilon(0.05));
        CHECK(isNear(heard.getHit(game.walker, floor).normal, {0.0f, 1.0f, 0.0f}, 0.01f));
    }

    TEST_CASE("Characters: the gravity scale makes one fall faster or not at all")
    {
        CharacterScene game({0.0f, 20.0f, 0.0f}, {.gravityScale = 2.0f});
        Entity floating = game.addCharacter(game.scene, {5.0f, 20.0f, 0.0f}, {.gravityScale = 0.0f});
        game.play();
        game.run(1.0f);
        CHECK(game.getPosition().y == doctest::Approx(20.0f - 9.81f).epsilon(0.03));
        CHECK(floating.getWorldPosition() == math::Vec3(5.0f, 20.0f, 0.0f));
    }

    TEST_CASE("Characters: one walks as fast as the script says and stops at once")
    {
        CharacterScene game;
        game.addFloor();
        game.walk = {4.0f, 0.0f, -3.0f};
        game.play();

        game.run(2.0f);
        CHECK(isNear(game.getPosition(), {8.0f, 0.0f, -6.0f}, 0.1f));
        CHECK(isNear(game.velocity, {4.0f, 0.0f, -3.0f}, 0.01f));
        CHECK(game.stepsInAir <= 2);

        game.walk = {};
        game.run(0.05f);
        const math::Vec3 stopped = game.getPosition();
        game.run(1.0f);
        CHECK(game.getPosition() == stopped);
    }

    TEST_CASE("Characters: one can not walk up or down by itself")
    {
        CharacterScene game;
        game.addFloor();
        game.walk = {2.0f, 50.0f, 0.0f};
        game.play();
        game.run(1.0f);
        CHECK(isNear(game.getPosition(), {2.0f, 0.0f, 0.0f}));
        CHECK(game.isOnGround);
    }

    TEST_CASE("Characters: a wall stops one, or it slides along")
    {
        CharacterScene game;
        HeardHits heard;
        const Entity floor = game.addFloor();
        const Entity wall = game.addWall(game.scene, {0.0f, 1.0f, -3.5f}, {100.0f, 4.0f, 1.0f});
        float side = 0.0f;

        SUBCASE("Straight on") {}
        SUBCASE("Slanted") { side = 3.0f; }

        game.walk = {side, 0.0f, -4.0f};
        game.play(heard.listen());
        game.run(3.0f);
        CHECK(isNear(game.getPosition(), {side * 3.0f, 0.0f, -2.68f}));
        CHECK(isNear(game.velocity, {side, 0.0f, 0.0f}));

        CHECK(heard.countAll() == 2);
        CHECK(heard.count(Kind::CollisionStart, game.walker, floor) == 1);
        CHECK(heard.count(Kind::CollisionStart, game.walker, wall) == 1);

        const Collision hit = heard.getHit(game.walker, wall);
        CHECK(hit.part == wall);
        CHECK(hit.speed == doctest::Approx(4.0f).epsilon(0.02));
        CHECK(isNear(hit.normal, {0.0f, 0.0f, 1.0f}, 0.01f));
        CHECK(hit.point.z == doctest::Approx(-3.0f).epsilon(0.01));

        game.walk = {0.0f, 0.0f, 4.0f};
        game.run(1.0f);
        CHECK(heard.count(Kind::CollisionEnd, game.walker, wall) == 1);
        CHECK(heard.countAll() == 3);
    }

    TEST_CASE("Characters: one climbs stairs and stays on them on the way down")
    {
        constexpr float k_height = 0.2f;
        constexpr float k_depth = 0.3f;
        constexpr int k_steps = 10;

        CharacterScene game({0.0f, 0.0f, 2.0f});
        game.addFloor();

        for(int i = 0; i < k_steps; ++i)
        {
            const float top = k_height * float(i + 1);
            game.addWall(game.scene, {0.0f, top * 0.5f, -k_depth * (float(i) + 0.5f)}, {4.0f, top, k_depth});
        }

        game.addWall(game.scene, {0.0f, 1.0f, -k_depth * float(k_steps) - 5.0f}, {4.0f, 2.0f, 10.0f});
        game.walk = {0.0f, 0.0f, -3.0f};
        game.play();
        game.run(0.1f);
        game.stepsInAir = 0;

        game.run(2.9f);
        CHECK(game.getPosition().y == doctest::Approx(2.0f).epsilon(0.01));
        CHECK(game.getPosition().z < -4.5f);
        CHECK(game.stepsInAir == 0);

        game.walk = {0.0f, 0.0f, 3.0f};
        game.run(3.0f);
        CHECK(std::abs(game.getPosition().y) < 0.02f);
        CHECK(game.getPosition().z > 0.5f);
        CHECK(game.stepsInAir == 0);
    }

    TEST_CASE("Characters: the step height decides what one climbs")
    {
        CharacterScene game;
        game.addFloor();
        bool climbs = true;

        SUBCASE("A lower step") { game.addWall(game.scene, {0.0f, 0.19f, -3.0f}, {4.0f, 0.38f, 2.0f}); }

        SUBCASE("A higher step")
        {
            game.addWall(game.scene, {0.0f, 0.22f, -3.0f}, {4.0f, 0.44f, 2.0f});
            climbs = false;
        }

        SUBCASE("It climbs nothing")
        {
            game.walker.get<Character>()->stepHeight = 0.0f;
            game.addWall(game.scene, {0.0f, 0.15f, -3.0f}, {4.0f, 0.3f, 2.0f});
            climbs = false;
        }

        game.walk = {0.0f, 0.0f, -2.0f};
        game.play();
        game.run(1.5f);
        CHECK((game.getPosition().z < -2.5f) == climbs);
        CHECK((game.getPosition().y > 0.25f) == climbs);
    }

    TEST_CASE("Characters: one walks up a slope, but not a steep one")
    {
        CharacterScene game;
        float degrees = 40.0f;
        bool climbs = true;

        SUBCASE("A slope it can walk on") {}

        SUBCASE("Too steep")
        {
            degrees = 60.0f;
            climbs = false;
        }

        SUBCASE("Too steep for this one")
        {
            game.walker.get<Character>()->steepestSlope = 30.0f;
            climbs = false;
        }

        game.addSlope(degrees);
        game.walk = {0.0f, 0.0f, -2.0f};
        game.play();
        game.run(2.0f);

        if(climbs)
        {
            const float top = game.getPosition().y;
            CHECK(top > 1.5f);
            CHECK(game.isOnGround);

            game.stepsInAir = 0;
            game.walk = {0.0f, 0.0f, 2.0f};
            game.run(2.0f);
            CHECK(game.getPosition().y == doctest::Approx(top - 4.0f * std::tan(math::radians(degrees))).epsilon(0.05));
            CHECK(game.stepsInAir == 0);
        }
        else
        {
            CHECK(game.getPosition().y < -1.0f);
            CHECK_FALSE(game.isOnGround);
        }
    }

    TEST_CASE("Characters: one jumps, and again in the air if the script wants")
    {
        CharacterScene game;
        game.addFloor();
        game.play();
        game.run(0.2f);
        CHECK(game.isOnGround);

        game.jump = 5.0f;
        game.run(0.3f);
        CHECK_FALSE(game.isOnGround);
        const float once = 25.0f / (2.0f * 9.81f);

        SUBCASE("Once")
        {
            game.run(0.5f);
            CHECK(game.highest == doctest::Approx(once).epsilon(0.06));
        }

        SUBCASE("Twice")
        {
            game.run(0.2f);
            game.jump = 5.0f;
            game.run(0.6f);
            CHECK(game.highest == doctest::Approx(once * 2.0f).epsilon(0.08));
        }

        game.run(1.5f);
        CHECK(game.isOnGround);
        CHECK(isNear(game.getPosition(), math::Vec3(0.0f), 0.01f));
    }

    TEST_CASE("Characters: a low ceiling ends a jump")
    {
        CharacterScene game;
        game.addFloor();
        game.addWall(game.scene, {0.0f, 2.6f, 0.0f}, {4.0f, 1.0f, 4.0f});
        game.play();
        game.run(0.2f);
        game.jump = 8.0f;
        game.run(0.35f);
        CHECK(game.highest < 0.31f);
        CHECK(game.isOnGround);
    }

    TEST_CASE("Characters: one rides on moving and turning platforms")
    {
        CharacterScene game({1.5f, 0.0f, 0.0f});
        Entity platform = game.addBox(game.scene, {0.0f, -0.5f, 0.0f}, {.kinematic = true}, {6.0f, 1.0f, 6.0f});
        math::Vec3 movement{0.0f};
        float turn = 0.0f;
        int step = 0;

        SUBCASE("Up") { movement.y = 2.0f; }
        SUBCASE("Down") { movement.y = -3.0f; }
        SUBCASE("To the side") { movement.x = 3.0f; }
        SUBCASE("Around") { turn = 1.0f; }

        game.play({.onFixedUpdate = [&](Actor&)
        {
            if(++step <= 30)
                return;

            platform.transform().position += movement / 60.0f;
            platform.transform().rotation = math::angleAxis(turn * float(step - 30) / 60.0f, math::Vec3(0.0f, 1.0f, 0.0f));
        }});

        game.run(0.45f);
        const auto getPlace = [&] { return math::Vec3(math::inverse(platform.getWorldMatrix()) * math::Vec4(game.getPosition(), 1.0f)); };
        const math::Vec3 place = getPlace();
        game.stepsInAir = 0;

        game.run(3.0f);
        CHECK(math::length(platform.getWorldPosition() - math::Vec3(0.0f, -0.5f, 0.0f)) + turn > 0.9f);
        CHECK(isNear(getPlace(), place, 0.12f));
        CHECK(game.isOnGround);
        CHECK(game.stepsInAir == 0);
    }

    TEST_CASE("Characters: one rides on boxes that stand on a lift")
    {
        CharacterScene game({0.0f, 1.0f, 0.0f});
        Entity lift = game.addBox(game.scene, {0.0f, -0.5f, 0.0f}, {.kinematic = true}, {6.0f, 1.0f, 6.0f});
        float mass = 0.0f;

        SUBCASE("A light box") { mass = 10.0f; }
        SUBCASE("A heavy box") { mass = 200.0f; }

        const Entity box = game.addBox(game.scene, {0.0f, 0.5f, 0.0f}, {.mass = mass});
        int step = 0;
        game.play({.onFixedUpdate = [&](Actor&) { lift.transform().position.y += ++step < 30 ? 0.0f : 2.0f / 60.0f; }});
        game.run(0.45f);
        game.stepsInAir = 0;
        game.run(3.0f);
        CHECK(lift.getWorldPosition().y > 5.0f);

        const math::Vec3 boxOnLift = box.getWorldPosition() - lift.getWorldPosition();
        const math::Vec3 feetOnBox = game.getPosition() - box.getWorldPosition();
        CHECK(boxOnLift.y == doctest::Approx(1.0f).epsilon(0.05));
        CHECK(feetOnBox.y == doctest::Approx(0.5f).epsilon(0.05));
        CHECK(std::hypot(boxOnLift.x, boxOnLift.z) < 0.2f);
        CHECK(std::hypot(feetOnBox.x, feetOnBox.z) < 0.2f);
        CHECK(game.stepsInAir == 0);
    }

    TEST_CASE("Characters: a jump takes the speed of the platform along")
    {
        CharacterScene game;
        Entity platform = game.addBox(game.scene, {0.0f, -0.5f, 0.0f}, {.kinematic = true}, {6.0f, 1.0f, 6.0f});
        game.play({.onFixedUpdate = [&](Actor&) { platform.transform().position.x += 3.0f / 60.0f; }});
        game.run(0.5f);
        const float place = game.getPosition().x - platform.getWorldPosition().x;
        game.jump = 5.0f;
        game.run(0.5f);
        CHECK_FALSE(game.isOnGround);
        game.run(1.0f);
        CHECK(game.isOnGround);
        CHECK(game.getPosition().x - platform.getWorldPosition().x == doctest::Approx(place).epsilon(0.05));
    }

    TEST_CASE("Characters: one pushes what is not too heavy")
    {
        CharacterScene game;
        game.addFloor();
        float mass = 20.0f;
        float strength = 300.0f;
        bool moves = true;

        SUBCASE("A light box") {}

        SUBCASE("A heavy box")
        {
            mass = 500.0f;
            moves = false;
        }

        SUBCASE("A light box without strength")
        {
            strength = 0.0f;
            moves = false;
        }

        game.walker.get<Character>()->strength = strength;
        const Entity box = game.addBox(game.scene, {0.0f, 0.5f, -2.0f}, {.mass = mass});
        game.walk = {0.0f, 0.0f, -2.0f};
        game.play();
        game.run(3.0f);

        if(moves)
            CHECK(box.getWorldPosition().z < -4.0f);
        else
            CHECK(isNear(box.getWorldPosition(), {0.0f, 0.5f, -2.0f}));

        CHECK(game.getPosition().z > box.getWorldPosition().z + 0.7f);
        CHECK(std::abs(game.getPosition().y) < 0.02f);
    }

    TEST_CASE("Characters: thrown things do not move one, doors do")
    {
        CharacterScene game;
        game.addFloor();
        math::Vec3 end{0.0f};
        float thrownSpeed = 0.0f;

        SUBCASE("A thrown ball") { thrownSpeed = -10.0f; }
        SUBCASE("A door") { end.z = -1.0f; }

        const bool isDoor = thrownSpeed == 0.0f;
        Entity thing = game.addBox(game.scene, {0.0f, 1.0f, 3.0f}, {.mass = 5.0f, .kinematic = isDoor}, isDoor ? math::Vec3(2.0f, 2.0f, 0.2f) : math::Vec3(0.5f));

        game.play({
            .onStart = [&](Actor& actor)
            {
                if(!isDoor)
                    actor.physics().findBody(thing).setLinearVelocity({0.0f, 1.0f, thrownSpeed});
            },
            .onFixedUpdate = [&](Actor&)
            {
                if(isDoor && thing.getTransform().position.z > -0.58f)
                    thing.transform().position.z -= 2.0f / 60.0f;
            }
        });

        game.run(4.0f);
        CHECK(isNear(game.getPosition(), end, 0.1f));
        CHECK(thing.getWorldPosition().z > game.getPosition().z + 0.3f);
    }

    TEST_CASE("Characters: a ball under the feet does not throw one into the air")
    {
        float highest = 0.0f;
        float fastest = 0.0f;
        float farthest = 0.0f;

        float startHeight = 0.0f;

        const auto play = [&](const math::Vec3& place, float radius, const math::Vec3& ballVelocity, const math::Vec3& walk)
        {
            CharacterScene game({0.0f, startHeight, 0.0f});
            game.addFloor();
            Entity ball = game.scene.createEntity();
            ball.transform().position = place;
            ball.add<SphereCollider>({.radius = radius});
            ball.add<RigidBody>({.mass = 2.0f});
            game.walk = walk;
            game.play({
                .onStart = [&](Actor& actor)
                {
                    actor.physics().findBody(ball).setLinearVelocity(ballVelocity);
                    actor.physics().findBody(ball).setAngularVelocity(math::cross(math::Vec3(0.0f, 1.0f, 0.0f), ballVelocity) / radius);
                },
                .onFixedUpdate = [&](Actor&) { fastest = std::max(fastest, std::hypot(game.velocity.x, game.velocity.z)); }
            });
            game.run(2.0f);
            highest = std::max(highest, game.highest);
            farthest = std::max(farthest, math::length(game.getPosition() - walk * 2.0f));
        };

        SUBCASE("It walks over the ball")
        {
            for(int i = 0; i < 20; ++i)
                play({0.02f * float(i), 0.2f, -2.0f}, 0.2f, math::Vec3(0.0f), {0.0f, 0.0f, -4.0f});

            CHECK(highest < 0.45f);
            CHECK(fastest < 5.5f);
            CHECK(farthest < 1.0f);
        }

        SUBCASE("It starts on the ball")
        {
            startHeight = 0.4f;

            for(int i = 0; i < 20; ++i)
                play({0.01f * float(i), 0.2f, -0.01f * float(i)}, 0.2f, math::Vec3(0.0f), {0.0f, 0.0f, -4.0f});

            CHECK(highest < 0.45f);
            CHECK(fastest < 5.0f);
            CHECK(farthest < 1.0f);
        }

        SUBCASE("The ball rolls against its feet")
        {
            for(int i = 0; i < 20; ++i)
                play({0.01f * float(i), 0.06f, -3.0f}, 0.06f, {0.0f, 0.0f, 10.0f}, math::Vec3(0.0f));

            CHECK(highest < 0.02f);
            CHECK(farthest < 0.05f);
        }
    }

    TEST_CASE("Characters: one falls with the box it stands on, and a box falls when it goes away")
    {
        CharacterScene game({0.0f, 1.0f, 0.0f});
        game.addFloor();
        Entity box;

        SUBCASE("The box below it goes away")
        {
            box = game.addBox(game.scene, {0.0f, 0.5f, 0.0f}, {});
            game.play();
            game.run(2.0f);
            CHECK(game.getPosition().y == doctest::Approx(1.0f).epsilon(0.01));
            game.next = [&](Actor&) { box.destroy(); };
            game.run(1.0f);
            CHECK(std::abs(game.getPosition().y) < 0.01f);
        }

        SUBCASE("It carries a box on its head and goes away")
        {
            game.walker.transform().position.y = 0.0f;
            box = game.addBox(game.scene, {0.0f, 2.4f, 0.0f}, {.lockRotation = true});
            game.play();
            game.run(3.0f);
            CHECK(box.getWorldPosition().y > 2.2f);
            game.next = [&](Actor&) { game.walker.transform().position.x = 10.0f; };
            game.run(1.5f);
            CHECK(box.getWorldPosition().y == doctest::Approx(0.5f).epsilon(0.05));
        }

        SUBCASE("It is deleted")
        {
            game.walker.transform().position.y = 0.0f;
            box = game.addBox(game.scene, {0.0f, 2.4f, 0.0f}, {.lockRotation = true});
            game.play();
            game.run(3.0f);
            game.next = [&](Actor&) { game.walker.destroy(); };
            game.run(1.5f);
            CHECK(box.getWorldPosition().y == doctest::Approx(0.5f).epsilon(0.05));
        }
    }

    TEST_CASE("Characters: two block each other and both hear it")
    {
        CharacterScene game;
        HeardHits heard;
        game.addFloor();
        const Entity other = game.addCharacter(game.scene, {0.0f, 0.0f, -3.0f});
        game.addActor(other);
        game.walk = {0.0f, 0.0f, -3.0f};

        game.play(heard.listen());
        game.run(2.0f);
        CHECK(isNear(other.getWorldPosition(), {0.0f, 0.0f, -3.0f}, 0.01f));
        CHECK(game.getPosition().z > -2.5f);
        CHECK(game.getPosition().z < -2.3f);
        CHECK(heard.count(Kind::CollisionStart, game.walker, other) == 1);
        CHECK(heard.count(Kind::CollisionStart, other, game.walker) == 1);
        CHECK(heard.getHit(other, game.walker).speed == doctest::Approx(3.0f).epsilon(0.05));
        CHECK(isNear(heard.getHit(other, game.walker).normal, {0.0f, 0.0f, -1.0f}, 0.05f));

        game.walk = {0.0f, 0.0f, 3.0f};
        game.run(1.0f);
        CHECK(heard.count(Kind::CollisionEnd, game.walker, other) == 1);
        CHECK(heard.count(Kind::CollisionEnd, other, game.walker) == 1);
    }

    TEST_CASE("Characters: two that walk into each other both stop")
    {
        CharacterScene game;
        game.addFloor();
        Entity other = game.addCharacter(game.scene, {0.1f, 0.0f, -6.0f});
        game.walk = {0.0f, 0.0f, -3.0f};
        game.play({.onFixedUpdate = [&](Actor& actor) { actor.physics().findCharacter(other).walk({0.0f, 0.0f, 3.0f}); }});
        game.run(0.9f);
        const float distance = math::length(game.getPosition() - other.getWorldPosition());
        CHECK(distance > 0.58f);
        CHECK(distance < 0.75f);
    }

    TEST_CASE("Characters: triggers notice one, and it walks through them")
    {
        CharacterScene game;
        HeardHits heard;
        game.addFloor();
        const Entity area = game.addArea(game.scene, {0.0f, 1.0f, -3.0f}, {4.0f, 2.0f, 2.0f});
        game.addActor(area);
        game.walk = {0.0f, 0.0f, -4.0f};
        game.play(heard.listen());

        game.run(0.7f);
        CHECK(heard.count(Kind::TriggerEnter, area, game.walker) == 1);
        CHECK(heard.count(Kind::TriggerEnter, game.walker, area) == 1);
        CHECK(heard.count(Kind::TriggerLeave, area, game.walker) == 0);

        game.run(0.8f);
        CHECK(game.getPosition().z == doctest::Approx(-6.0f).epsilon(0.02));
        CHECK(heard.count(Kind::TriggerLeave, area, game.walker) == 1);
        CHECK(heard.count(Kind::TriggerLeave, game.walker, area) == 1);
    }

    TEST_CASE("Characters: a trigger notices one that only stands in it")
    {
        CharacterScene game;
        HeardHits heard;
        game.addFloor();
        const Entity area = game.addArea(game.scene, {0.0f, 1.0f, 0.0f}, math::Vec3(2.0f));
        game.addActor(area);
        game.play(heard.listen());
        game.run(3.0f);
        CHECK(heard.count(Kind::TriggerEnter, area, game.walker) == 1);
        CHECK(heard.count(Kind::TriggerLeave, area, game.walker) == 0);

        game.next = [&](Actor&) { game.walker.transform().position.x = 20.0f; };
        game.run(0.2f);
        CHECK(heard.count(Kind::TriggerLeave, area, game.walker) == 1);
    }

    TEST_CASE("Characters: rays hit one and its head, and it carries its own area")
    {
        CharacterScene game;
        HeardHits heard;
        game.addFloor();
        Entity head = game.scene.createEntity();
        head.setParent(game.walker);
        head.transform().position = {0.0f, 2.0f, 0.0f};
        head.add<SphereCollider>({.radius = 0.2f});
        Entity ears = game.scene.createEntity();
        ears.setParent(game.walker);
        ears.add<SphereCollider>({.radius = 2.0f, .trigger = true});
        game.addActor(ears);
        const Entity box = game.addBox(game.scene, {1.5f, 0.5f, -5.0f}, {});
        game.walk = {0.0f, 0.0f, -4.0f};

        game.play(heard.listen());
        game.run(1.25f);
        CHECK(heard.count(Kind::TriggerEnter, ears, box) == 1);
        CHECK(heard.count(Kind::TriggerEnter, ears, game.walker) == 0);
        int rays = 0;

        game.next = [&](Actor& actor)
        {
            const math::Vec3 position = game.getPosition();
            const auto body = actor.physics().raycast({.from = position + math::Vec3(-3.0f, 1.0f, 0.0f), .direction = {1.0f, 0.0f, 0.0f}});
            REQUIRE(body);
            CHECK(body->entity == game.walker);
            CHECK(body->part == game.walker);
            CHECK(body->distance == doctest::Approx(2.7f).epsilon(0.02));

            const auto shotHead = actor.physics().raycast({.from = position + math::Vec3(-3.0f, 2.1f, 0.0f), .direction = {1.0f, 0.0f, 0.0f}});
            REQUIRE(shotHead);
            CHECK(shotHead->entity == game.walker);
            CHECK(shotHead->part == head);

            const auto own = actor.physics().raycast({.from = position + math::Vec3(0.0f, 1.0f, 0.0f), .direction = {0.0f, -1.0f, 0.0f}, .ignore = actor.entity()});
            REQUIRE(own);
            CHECK(own->entity != game.walker);

            const std::vector<Entity> near = actor.physics().findInSphere(position, 1.0f);
            CHECK(std::ranges::count(near, game.walker) == 1);
            ++rays;
        };

        game.run(1.25f);
        CHECK(rays == 1);
        CHECK(game.getPosition().z == doctest::Approx(-10.0f).epsilon(0.02));
        CHECK(heard.count(Kind::TriggerLeave, ears, box) == 1);
    }

    TEST_CASE("Characters: things inside one that physics moves do not push it")
    {
        CharacterScene game;
        game.addFloor();
        Entity tail = game.addBox(game.scene, {0.0f, 1.0f, 0.0f}, {}, math::Vec3(0.5f));
        tail.setParent(game.walker);
        game.play();
        game.run(1.0f);
        CHECK(isNear(game.getPosition(), math::Vec3(0.0f), 0.01f));
        CHECK(game.isOnGround);
    }

    TEST_CASE("Characters: the script turns one, and it stays upright")
    {
        CharacterScene game;
        game.addFloor();
        math::Quat rotation = math::angleAxis(1.0f, math::Vec3(0.0f, 1.0f, 0.0f));

        SUBCASE("Around") {}
        SUBCASE("It leans") { rotation = rotation * math::angleAxis(0.5f, math::Vec3(1.0f, 0.0f, 0.0f)); }

        game.walk = {0.0f, 0.0f, -2.0f};
        game.next = [&](Actor&) { game.walker.transform().rotation = rotation; };
        game.play();
        game.run(1.0f);
        CHECK(game.walker.getTransform().rotation == rotation);
        CHECK(isNear(game.getPosition(), {0.0f, 0.0f, -2.0f}));
    }

    TEST_CASE("Characters: a script puts one somewhere else")
    {
        CharacterScene game;
        game.addFloor();
        game.addWall(game.scene, {0.0f, 1.0f, -3.0f}, {100.0f, 4.0f, 1.0f});
        game.walk = {1.0f, 0.0f, 0.0f};
        game.play();
        game.run(0.5f);
        game.next = [&](Actor&) { game.walker.transform().position = {10.0f, 2.0f, -10.0f}; };
        game.run(0.1f);
        CHECK(isNear(game.getPosition(), {10.1f, 2.0f, -10.0f}, 0.2f));
        CHECK_FALSE(game.isOnGround);
        CHECK(math::length(game.velocity) < 3.0f);
        game.run(0.9f);
        CHECK(isNear(game.getPosition(), {11.0f, 0.0f, -10.0f}, 0.1f));
    }

    TEST_CASE("Characters: changes in the middle of the game keep the speed")
    {
        CharacterScene game({0.0f, 10.0f, 0.0f});
        game.addFloor();
        HeardHits heard;
        game.play(heard.listen());
        game.run(0.5f);
        game.next = [&](Actor&) { game.walker.get<Character>()->height = 1.0f; };
        game.run(0.5f);
        CHECK(game.getPosition().y == doctest::Approx(10.0f - 0.5f * 9.81f).epsilon(0.03));
        game.run(1.0f);
        CHECK(game.isOnGround);
        CHECK(heard.countAll() == 1);

        game.next = [&](Actor& actor)
        {
            game.walker.get<Character>()->height = 1.5f;
            CHECK(actor.character().isOnGround());
        };
        game.run(0.5f);
        CHECK(game.isOnGround);
        CHECK(heard.countAll() == 1);
    }

    TEST_CASE("Characters: one that goes away ends its touches")
    {
        CharacterScene game;
        HeardHits heard;
        const Entity floor = game.addFloor();
        const Entity remembered = game.walker;
        game.addActor(floor);
        game.play(heard.listen());
        game.run(0.5f);
        CHECK(heard.count(Kind::CollisionStart, floor, game.walker) == 1);

        SUBCASE("It is deleted") { game.next = [&](Actor&) { game.walker.destroy(); }; }
        SUBCASE("It loses its Character") { game.next = [&](Actor&) { game.walker.remove<Character>(); }; }

        game.run(0.2f);
        CHECK(heard.count(Kind::CollisionEnd, floor, remembered) == 1);
    }

    TEST_CASE("Characters: one moves as its entity, even with a Rigid Body, a parent and a scale")
    {
        CharacterScene game;
        game.addFloor();

        SUBCASE("With a Rigid Body")
        {
            game.walker.add<RigidBody>({});
            game.walk = {0.0f, 0.0f, -2.0f};
            game.play({.onStart = [&](Actor& actor)
            {
                CHECK(actor.character().isValid());
                CHECK_FALSE(actor.physics().findBody(game.walker).isValid());
            }});
            game.run(1.0f);
            CHECK(isNear(game.getPosition(), {0.0f, 0.0f, -2.0f}));
        }

        SUBCASE("In a turned parent")
        {
            Entity parent = game.scene.createEntity();
            parent.transform().position = {5.0f, 0.0f, 0.0f};
            parent.transform().rotation = math::angleAxis(1.0f, math::Vec3(0.0f, 1.0f, 0.0f));
            game.walker.setParent(parent);
            game.walk = {0.0f, 0.0f, -2.0f};
            game.play();
            game.run(1.0f);
            CHECK(isNear(game.getPosition(), {0.0f, 0.0f, -2.0f}));
            CHECK(isNear(game.walker.getTransform().position, math::Vec3(math::inverse(parent.getWorldMatrix()) * math::Vec4(game.getPosition(), 1.0f))));
        }

        SUBCASE("Twice as large")
        {
            game.walker.transform().scale = math::Vec3(2.0f);
            game.addWall(game.scene, {0.0f, 3.0f, -3.5f}, {100.0f, 1.0f, 1.0f});
            game.walk = {0.0f, 0.0f, -2.0f};
            game.play();
            game.run(3.0f);
            CHECK(isNear(game.getPosition(), {0.0f, 0.0f, -2.38f}));
        }
    }

    TEST_CASE("Characters: a script can ask one of another object, and a missing one does nothing")
    {
        CharacterScene game;
        game.addFloor();
        const Entity other = game.addCharacter(game.scene, {3.0f, 0.0f, 0.0f});
        Entity ears = game.scene.createEntity();
        ears.setParent(other);
        const Entity box = game.addBox(game.scene, {-3.0f, 0.5f, 0.0f}, {});

        game.play({.onFixedUpdate = [&](Actor& actor)
        {
            engine::GamePhysics& physics = actor.physics();
            CHECK(physics.findCharacter(other).getEntity() == other);
            CHECK(physics.findCharacter(ears) == physics.findCharacter(other));
            physics.findCharacter(ears).walk({0.0f, 0.0f, -1.0f});

            engine::GameCharacter none = physics.findCharacter(box);
            CHECK_FALSE(none.isValid());
            CHECK_FALSE(none.isOnGround());
            CHECK(none.getVelocity() == math::Vec3(0.0f));
            none.walk({1.0f, 0.0f, 0.0f});
            none.jump(5.0f);
            CHECK_FALSE(physics.findCharacter({}).isValid());

            const float wrong = std::numeric_limits<float>::quiet_NaN();
            actor.character().walk({wrong, 0.0f, 0.0f});
            actor.character().jump(wrong);
        }});

        game.run(1.0f);
        CHECK(isNear(other.getWorldPosition(), {3.0f, 0.0f, -1.0f}));
        CHECK(isNear(box.getWorldPosition(), {-3.0f, 0.5f, 0.0f}));
        CHECK(isNear(game.getPosition(), math::Vec3(0.0f), 0.01f));
    }

    TEST_CASE("Characters: many bodies make a new physics world, and one walks on in it")
    {
        constexpr int k_side = 260;

        CharacterScene game;
        game.addFloor();
        game.walk = {0.0f, 0.0f, -2.0f};
        game.play();
        game.run(1.0f);

        game.next = [&](Actor& actor)
        {
            for(int i = 0; i < k_side * k_side; ++i)
                game.addWall(actor.scene(), {float(i % k_side) * 2.0f, -20.0f, float(i / k_side) * 2.0f});
        };

        game.run(1.0f);
        CHECK(isNear(game.getPosition(), {0.0f, 0.0f, -4.0f}, 0.1f));
        CHECK(game.isOnGround);
    }

    TEST_CASE("Characters: one is saved with the scene")
    {
        const Character settings{.center = {0.1f, 0.5f, 0.2f}, .radius = 0.25f, .height = 1.0f, .steepestSlope = 35.0f, .stepHeight = 0.2f, .mass = 40.0f, .strength = 120.0f, .gravityScale = 1.5f};
        Scene scene("Test");
        const engine::AssetStore assets;
        const engine::assets::AssetDatabase database;

        const auto load = [&scene](const nlohmann::json& json)
        {
            Entity loaded = scene.createEntity();
            engine::readObject(json, loaded, [](engine::Primitive) { return engine::MeshId{}; });
            return loaded;
        };

        const nlohmann::json json = nlohmann::json::parse(engine::writeObject(CharacterScene::addCharacter(scene, math::Vec3(0.0f), settings), assets, database).dump());
        Entity loaded = load(json);
        REQUIRE(loaded.get<Character>());
        CHECK(*loaded.get<Character>() == settings);

        nlohmann::json shortest = json;
        shortest["character"] = nlohmann::json::object();
        loaded = load(shortest);
        REQUIRE(loaded.get<Character>());
        CHECK(*loaded.get<Character>() == Character{});
    }
} //namespace vlx::tests

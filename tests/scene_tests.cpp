#include "engine/components/name.hpp"
#include "engine/components/transform.hpp"
#include "engine/scene.hpp"
#include "engine/world.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vlx::tests
{
    using engine::Entity;
    using engine::Scene;
    using engine::components::Name;
    using engine::components::Transform;

    static float getLargestDifference(const math::Mat4& first, const math::Mat4& second)
    {
        float largest = 0.0f;

        for(int column = 0; column < 4; ++column)
        {
            for(int row = 0; row < 4; ++row)
                largest = std::max(largest, std::abs(first[column][row] - second[column][row]));
        }

        return largest;
    }

    TEST_CASE("Scene: a child follows its moved, rotated and scaled parent")
    {
        Scene scene("Test");
        Entity parent = scene.createEntity();
        Entity child = scene.createEntity();
        REQUIRE(child.setParent(parent));

        parent.transform() = {{10.0f, 0.0f, 0.0f}, math::angleAxis(math::radians(90.0f), {0.0f, 1.0f, 0.0f}), math::Vec3(2.0f)};
        child.transform() = {};
        child.transform().position = {1.0f, 0.0f, 0.0f};
        CHECK(math::length(child.getWorldPosition() - math::Vec3(10.0f, 0.0f, -2.0f)) < 0.0001f);

        parent.transform().position.y = 5.0f;
        CHECK(math::length(child.getWorldPosition() - math::Vec3(10.0f, 5.0f, -2.0f)) < 0.0001f);
    }

    TEST_CASE("Scene: an entity stays in place when it gets a new parent")
    {
        Scene scene("Test");
        Entity table = scene.createEntity();
        Entity shelf = scene.createEntity();
        Entity cup = scene.createEntity();

        table.transform() = {{4.0f, 1.0f, -3.0f}, math::angleAxis(math::radians(30.0f), {0.0f, 1.0f, 0.0f}), math::Vec3(0.5f)};
        shelf.transform() = {{-7.0f, 2.0f, 5.0f}, math::angleAxis(math::radians(-75.0f), {1.0f, 0.0f, 0.0f}), math::Vec3(3.0f)};
        cup.transform() = {{1.0f, 2.0f, 3.0f}, math::angleAxis(math::radians(45.0f), {0.0f, 0.0f, 1.0f}), math::Vec3(2.0f)};

        const math::Mat4 before = cup.getWorldMatrix();

        REQUIRE(cup.setParent(table));
        CHECK(cup.getParent() == table);
        CHECK(getLargestDifference(cup.getWorldMatrix(), before) < 0.0001f);

        REQUIRE(cup.setParent(shelf));
        CHECK(cup.getParent() == shelf);
        CHECK(getLargestDifference(cup.getWorldMatrix(), before) < 0.0001f);

        REQUIRE(cup.setParent({}));
        CHECK_FALSE(cup.getParent().isValid());
        CHECK(getLargestDifference(cup.getWorldMatrix(), before) < 0.0001f);
    }

    TEST_CASE("Scene: an entity can not go under itself or its own child")
    {
        Scene scene("Test");
        Entity top = scene.createEntity();
        Entity middle = scene.createEntity();
        Entity bottom = scene.createEntity();
        REQUIRE(middle.setParent(top));
        REQUIRE(bottom.setParent(middle));

        CHECK_FALSE(top.setParent(top));
        CHECK_FALSE(top.setParent(middle));
        CHECK_FALSE(top.setParent(bottom));

        CHECK_FALSE(top.getParent().isValid());
        CHECK(middle.getParent() == top);
        CHECK(bottom.getParent() == middle);

        Scene other("Other");
        CHECK_FALSE(top.setParent(other.createEntity()));
        CHECK_FALSE(top.getParent().isValid());
    }

    TEST_CASE("Scene: a mirrored transform survives matrix and back")
    {
        const math::Quat rotation = math::normalize(math::fromEuler({0.4f, -1.1f, 2.0f}));

        for(const math::Vec3 scale : {math::Vec3(2.0f, 3.0f, 4.0f), math::Vec3(-1.0f, 1.0f, 1.0f), math::Vec3(1.0f, -2.0f, 1.0f), math::Vec3(1.0f, 1.0f, -0.5f), math::Vec3(-1.0f, -2.0f, -3.0f)})
        {
            CAPTURE(scale.x);
            CAPTURE(scale.y);
            CAPTURE(scale.z);

            const math::Mat4 matrix = Transform{{1.0f, 2.0f, 3.0f}, rotation, scale}.matrix();
            CHECK(getLargestDifference(Transform::fromMatrix(matrix).matrix(), matrix) < 0.0001f);
        }
    }

    TEST_CASE("Scene: deleting a parent deletes its children and old handles stay dead")
    {
        Scene scene("Test");
        Entity parent = scene.createEntity();
        Entity child = scene.createEntity();
        Entity grandchild = scene.createEntity();
        Entity neighbour = scene.createEntity();
        REQUIRE(child.setParent(parent));
        REQUIRE(grandchild.setParent(child));
        child.add<Name>({"Child"});
        neighbour.add<Name>({"Neighbour"});

        Entity(parent).destroy();

        CHECK_FALSE(parent.isValid());
        CHECK_FALSE(child.isValid());
        CHECK_FALSE(grandchild.isValid());
        CHECK(scene.getEntityCount() == 1);
        REQUIRE(neighbour.get<Name>());
        CHECK(neighbour.get<Name>()->value == "Neighbour");

        bool reusesSlot = false;

        for(int i = 0; i < 3; ++i)
        {
            Entity added = scene.createEntity();
            added.add<Name>({"New"});
            reusesSlot |= added.getId().index == child.getId().index;
        }

        REQUIRE(reusesSlot);
        CHECK_FALSE(child.isValid());
        CHECK(child.get<Name>() == nullptr);

        Entity(child).destroy();
        CHECK(scene.getEntityCount() == 4);
    }

    static std::vector<Entity> getChangedSince(Scene& scene, uint64_t revision)
    {
        const auto changes = scene.getChangesSince(revision);
        REQUIRE(changes);

        std::vector<Entity> result;

        for(const Scene::Change& change : *changes)
            result.emplace_back(&scene, change.entity);

        return result;
    }

    TEST_CASE("Scene: every reader gets the changes since its own last look")
    {
        Scene scene("Test");
        Entity table = scene.createEntity();
        Entity cup = scene.createEntity();
        Entity lamp = scene.createEntity();
        scene.createEntity();

        const uint64_t first = scene.getRevision();
        CHECK(getChangedSince(scene, first).empty());

        cup.add<Name>({"Cup"});
        const uint64_t second = scene.getRevision();
        REQUIRE(cup.setParent(table));
        Entity(lamp).destroy();

        CHECK(getChangedSince(scene, first) == std::vector{cup, lamp});
        CHECK(getChangedSince(scene, second) == std::vector{cup, lamp});

        const uint64_t third = scene.getRevision();
        table.transform().position = {1.0f, 2.0f, 3.0f};
        CHECK(getChangedSince(scene, third).empty());

        cup.remove<Name>();
        CHECK(getChangedSince(scene, third) == std::vector{cup});
        CHECK(getChangedSince(scene, second) == std::vector{cup, lamp, cup});
    }

    TEST_CASE("Scene: a reader that is too far behind is told to read everything")
    {
        Scene scene("Test");

        for(int i = 0; i < 10; ++i)
            scene.createEntity();

        CHECK_FALSE(scene.getChangesSince(0));
        CHECK_FALSE(scene.getChangesSince(scene.getRevision() + 1));

        const uint64_t start = scene.getRevision();

        for(int i = 0; i < 100; ++i)
        {
            const uint64_t before = scene.getRevision();
            Entity spawned = scene.createEntity();
            spawned.add<Name>({"Spawned"});
            Entity(spawned).destroy();
            CHECK(getChangedSince(scene, before) == std::vector{spawned});
        }

        CHECK_FALSE(scene.getChangesSince(start));

        const uint64_t full = scene.getRevision();
        scene.clear();
        CHECK_FALSE(scene.getChangesSince(full));
        CHECK_FALSE(scene.clone()->getChangesSince(full));
    }

    TEST_CASE("Scene: the play mode copy has the same entities and its changes stay in the copy")
    {
        engine::World world;
        Scene& edited = world.createScene("Test");
        Entity parent = edited.createEntity();
        Entity child = edited.createEntity();
        REQUIRE(child.setParent(parent));
        child.transform().position = {1.0f, 2.0f, 3.0f};
        child.add<Name>({"Child"});

        Scene& copy = world.copyScene(edited);
        Entity copiedParent(&copy, parent.getId());
        Entity copiedChild(&copy, child.getId());

        REQUIRE(copiedChild.isValid());
        REQUIRE(copiedChild.get<Name>());
        CHECK(copiedChild.getParent() == copiedParent);
        CHECK(copiedChild.getTransform() == child.getTransform());
        CHECK(copiedChild.get<Name>()->value == "Child");

        copiedChild.transform().position = {9.0f, 9.0f, 9.0f};
        copiedChild.get<Name>()->value = "Changed";
        CHECK(child.getTransform().position == math::Vec3(1.0f, 2.0f, 3.0f));
        CHECK(child.get<Name>()->value == "Child");

        copiedParent.destroy();
        copy.createEntity();
        CHECK(copy.getEntityCount() == 1);
        CHECK(edited.getEntityCount() == 2);

        world.destroyScene(copy);
        CHECK(child.isValid());
        CHECK(child.getParent() == parent);
    }
} //namespace vlx::tests

#include "history/history.hpp"

#include "engine/components/transform.hpp"
#include "engine/scene.hpp"

#include <doctest/doctest.h>

#include <string>

namespace vlx::tests
{
    using editor::history::History;
    using engine::Entity;
    using engine::Scene;
    using engine::components::Transform;

    static void moveTo(History& history, Entity entity, float x)
    {
        Transform transform = entity.getTransform();
        transform.position.x = x;
        history.set(entity, transform, "Move");
    }

    TEST_CASE("Undo: a drag over many frames is one step")
    {
        Scene scene("Test");
        Entity box = scene.createEntity();
        History history;

        for(int frame = 1; frame <= 100; ++frame)
        {
            moveTo(history, box, static_cast<float>(frame));
            history.endFrame(true);
        }

        history.endFrame(false);
        CHECK(box.getTransform().position.x == 100.0f);
        CHECK(history.getUndoLabel() == "Move");

        moveTo(history, box, 200.0f);
        history.endFrame(false);

        history.undo();
        CHECK(box.getTransform().position.x == 100.0f);

        history.undo();
        CHECK(box.getTransform() == Transform{});
        CHECK_FALSE(history.canUndo());

        history.redo();
        CHECK(box.getTransform().position.x == 100.0f);

        history.redo();
        CHECK(box.getTransform().position.x == 200.0f);
        CHECK_FALSE(history.canRedo());
    }

    TEST_CASE("Undo: a parent change restores parent, place in the list and transform")
    {
        Scene scene("Test");
        Entity first = scene.createEntity();
        Entity second = scene.createEntity();
        Entity third = scene.createEntity();
        Entity folder = scene.createEntity();

        second.transform() = {{1.0f, 2.0f, 3.0f}, math::angleAxis(0.5f, {0.0f, 1.0f, 0.0f}), math::Vec3(2.0f)};
        folder.transform() = {{-4.0f, 0.0f, 6.0f}, math::angleAxis(1.2f, {1.0f, 0.0f, 0.0f}), math::Vec3(3.0f)};
        const Transform before = second.getTransform();

        History history;
        REQUIRE(history.setParent(second, folder, "Change Parent"));
        history.endFrame(false);
        const Transform after = second.getTransform();
        REQUIRE(second.getParent() == folder);
        REQUIRE(after != before);

        history.undo();
        CHECK_FALSE(second.getParent().isValid());
        CHECK(second.getTransform() == before);
        CHECK(first.getSiblingIndex() == 0);
        CHECK(second.getSiblingIndex() == 1);
        CHECK(third.getSiblingIndex() == 2);
        CHECK(folder.getChildCount() == 0);

        history.redo();
        CHECK(second.getParent() == folder);
        CHECK(second.getTransform() == after);
    }

    TEST_CASE("Undo: a new edit clears redo, undo does nothing during a drag or on a deleted entity")
    {
        Scene scene("Test");
        Entity box = scene.createEntity();
        History history;

        moveTo(history, box, 1.0f);
        history.endFrame(false);

        SUBCASE("A new edit clears redo")
        {
            history.undo();
            REQUIRE(history.canRedo());

            moveTo(history, box, 5.0f);
            history.endFrame(false);
            CHECK_FALSE(history.canRedo());

            history.redo();
            CHECK(box.getTransform().position.x == 5.0f);
        }

        SUBCASE("Undo during a drag does nothing")
        {
            moveTo(history, box, 2.0f);
            history.endFrame(true);
            CHECK_FALSE(history.canUndo());

            history.undo();
            CHECK(box.getTransform().position.x == 2.0f);

            history.endFrame(false);
            history.undo();
            CHECK(box.getTransform().position.x == 1.0f);
        }

        SUBCASE("Undo leaves a new entity in the place of a deleted one alone")
        {
            Entity(box).destroy();
            Entity added = scene.createEntity();
            REQUIRE(added.getId().index == box.getId().index);
            added.transform().position.x = 7.0f;

            history.undo();
            CHECK(added.getTransform().position.x == 7.0f);

            history.redo();
            CHECK(added.getTransform().position.x == 7.0f);
        }
    }

    TEST_CASE("Undo: steps of objects that are gone are removed, all others stay")
    {
        Scene scene("Test");
        Entity box = scene.createEntity();
        Entity gone = scene.createEntity();
        Entity folder = scene.createEntity();
        History history;

        moveTo(history, box, 1.0f);
        history.endFrame(false);

        moveTo(history, box, 2.0f);
        moveTo(history, gone, 2.0f);
        history.endFrame(false);

        history.setParent(box, folder, "Change Parent");
        history.endFrame(false);

        SUBCASE("Object and parent")
        {
            const uint64_t revision = history.getRevision();
            gone.destroy();
            box.setParent({});
            folder.destroy();
            history.removeLost();
            CHECK(history.getRevision() != revision);
            CHECK(history.getUndoLabel() == "Move");

            history.undo();
            CHECK(box.getTransform().position.x == 1.0f);

            history.undo();
            CHECK(box.getTransform().position.x == 0.0f);
            CHECK_FALSE(history.canUndo());
        }

        SUBCASE("The step that is still open")
        {
            moveTo(history, gone, 3.0f);
            gone.destroy();
            history.removeLost();
            CHECK(history.canUndo());

            moveTo(history, box, 5.0f);
            history.endFrame(false);
            history.undo();
            CHECK(box.getParent() == folder);
            CHECK(box.getTransform().position.x == 2.0f);
        }
    }
} //namespace vlx::tests

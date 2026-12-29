#include "scene_tree.hpp"

#include "engine/components/light.hpp"
#include "engine/components/name.hpp"
#include "engine/scene.hpp"

#include "icons.hpp"

#include "vellumix/ui/tree_view.hpp"

#include <doctest/doctest.h>

#include <cstddef>
#include <format>
#include <random>
#include <string>
#include <vector>

namespace vlx::tests
{
    using editor::SceneTree;
    using engine::Entity;
    using engine::Scene;
    using engine::components::Name;
    using engine::components::PointLight;

    static bool showsEntity(const SceneTree& tree, const ui::TreeItem& item, Entity entity)
    {
        const auto* name = entity.get<Name>();
        const std::string text = name ? name->value : std::format("Entity {}", entity.getId().index);

        return tree.getEntity(&item) == entity && tree.findItem(entity) == &item && item.getText() == text && item.getIcon() == editor::icons::find(entity);
    }

    static bool showsChildren(const SceneTree& tree, const ui::TreeItem& item, Entity entity)
    {
        bool isRight = item.getChildCount() == entity.getChildCount();
        size_t index = 0;

        entity.eachChild([&](Entity child)
        {
            isRight = isRight && showsEntity(tree, item.getChild(index), child) && showsChildren(tree, item.getChild(index), child);
            ++index;
        });

        return isRight;
    }

    static bool showsScene(const SceneTree& tree, const ui::TreeView& view, Scene& scene)
    {
        bool isRight = tree.getItemCount() == scene.getEntityCount();
        size_t index = 0;

        scene.eachRoot([&](Entity root)
        {
            isRight = isRight && index < view.getItemCount() && showsEntity(tree, view.getItem(index), root) && showsChildren(tree, view.getItem(index), root);
            ++index;
        });

        return isRight && index == view.getItemCount();
    }

    static std::vector<Entity> addEntities(Scene& scene, int count)
    {
        std::vector<Entity> entities;

        for(int i = 0; i < count; ++i)
            entities.push_back(scene.createEntity());

        return entities;
    }

    TEST_CASE("Hierarchy: only the lines of changed entities change")
    {
        Scene scene("Test");
        std::vector<Entity> entities = addEntities(scene, 20);
        REQUIRE(entities[3].setParent(entities[1]));

        ui::TreeView view;
        SceneTree tree(view);
        CHECK(tree.update(&scene));
        CHECK(showsScene(tree, view, scene));
        CHECK_FALSE(tree.update(&scene));

        ui::TreeItem* opened = tree.findItem(entities[1]);
        ui::TreeItem* selected = tree.findItem(entities[3]);
        opened->setOpen(true);
        view.setSelected(selected);

        tree.findItem(entities[10])->setText("Untouched");
        Entity(entities[5]).destroy();
        entities[6].add<Name>({"Lamp"});
        entities[6].add<PointLight>();
        scene.createEntity().setParent(entities[1]);
        CHECK(tree.update(&scene));

        CHECK(tree.findItem(entities[10])->getText() == "Untouched");
        CHECK(tree.findItem(entities[5]) == nullptr);
        CHECK(tree.findItem(entities[6])->getText() == "Lamp");
        CHECK(tree.findItem(entities[1]) == opened);
        CHECK(opened->isOpen());
        CHECK(opened->getChildCount() == 2);
        CHECK(view.getSelected() == selected);

        tree.updateLook(entities[10]);
        CHECK(showsScene(tree, view, scene));
    }

    TEST_CASE("Hierarchy: the icon of a parent follows its first and last child")
    {
        Scene scene("Test");
        std::vector<Entity> entities = addEntities(scene, 10);

        ui::TreeView view;
        SceneTree tree(view);
        tree.update(&scene);

        const ui::IconFunction single = tree.findItem(entities[0])->getIcon();
        REQUIRE(entities[1].setParent(entities[0]));
        tree.update(&scene);
        CHECK(tree.findItem(entities[0])->getIcon() != single);

        SUBCASE("The child moves away")
        {
            REQUIRE(entities[1].setParent(entities[2]));
        }

        SUBCASE("The child is deleted")
        {
            entities[1].destroy();
        }

        tree.update(&scene);
        CHECK(tree.findItem(entities[0])->getIcon() == single);
        CHECK(showsScene(tree, view, scene));
    }

    TEST_CASE("Hierarchy: a parent and its child can change places in one update")
    {
        Scene scene("Test");
        std::vector<Entity> entities = addEntities(scene, 20);
        Entity top = entities[0];
        Entity middle = entities[1];
        Entity bottom = entities[2];
        REQUIRE(middle.setParent(top));
        REQUIRE(bottom.setParent(middle));

        ui::TreeView view;
        SceneTree tree(view);
        tree.update(&scene);

        REQUIRE(middle.setParent({}));
        REQUIRE(top.setParent(bottom));
        REQUIRE(bottom.setParent({}));
        REQUIRE(middle.setParent(top));
        tree.update(&scene);
        CHECK(showsScene(tree, view, scene));
    }

    TEST_CASE("Hierarchy: play mode shows the copied scene and keeps the opened lines")
    {
        Scene scene("Test");
        std::vector<Entity> entities = addEntities(scene, 10);
        REQUIRE(entities[1].setParent(entities[0]));

        ui::TreeView view;
        SceneTree tree(view);
        tree.update(&scene);
        tree.findItem(entities[0])->setOpen(true);

        const auto copy = scene.clone();
        Entity(copy.get(), entities[2].getId()).destroy();
        copy->createEntity();
        tree.update(copy.get());
        CHECK(showsScene(tree, view, *copy));
        CHECK(tree.findItem(entities[0])->isOpen());

        tree.update(&scene);
        CHECK(showsScene(tree, view, scene));

        tree.update(nullptr);
        CHECK(tree.getItemCount() == 0);
        CHECK(view.getItemCount() == 0);
    }

    TEST_CASE("Hierarchy: the list is right after thousands of random changes")
    {
        std::mt19937 random(7);
        const auto roll = [&random](size_t count) { return static_cast<size_t>(random() % count); };

        Scene scene("Test");
        std::vector<Entity> entities = addEntities(scene, 60);

        ui::TreeView view;
        view.setMultiSelect(true);
        SceneTree tree(view);
        int wrong = 0;
        int lostItems = 0;

        for(int round = 0; round < 3000; ++round)
        {
            const Entity watched = entities[roll(entities.size())];
            const ui::TreeItem* watchedItem = tree.findItem(watched);

            for(size_t change = roll(6) + 1; change > 0; --change)
            {
                Entity entity = entities[roll(entities.size())];
                const Entity other = entities[roll(entities.size())];

                switch(roll(8))
                {
                    case 0:
                    case 1:
                        entities.push_back(scene.createEntity());
                        entities.back().setParent(roll(2) == 0 ? other : Entity{});
                        break;

                    case 2:
                        if(entities.size() > 40)
                            entity.destroy();
                        break;

                    case 3:
                        entity.setParent(other);
                        break;

                    case 4:
                        entity.setParent(other, roll(4));
                        break;

                    case 5:
                        entity.setParent(entity.getParent(), roll(10));
                        break;

                    case 6:
                        entity.setParent({}, roll(20));
                        break;

                    default:
                        if(entity.get<PointLight>())
                            entity.remove<PointLight>();
                        else
                            entity.add<PointLight>();

                        entity.add<Name>({std::format("Name {}", round)});
                        break;
                }

                std::erase_if(entities, [](Entity known) { return !known.isValid(); });

                if(entities.empty())
                    entities = addEntities(scene, 60);
            }

            if(round % 500 == 499)
            {
                scene.clear();
                entities = addEntities(scene, 60);
            }

            tree.update(&scene);
            wrong += showsScene(tree, view, scene) ? 0 : 1;
            lostItems += watched.isValid() && watchedItem && tree.findItem(watched) != watchedItem ? 1 : 0;
            view.selectAll();
        }

        CHECK(wrong == 0);
        CHECK(lostItems == 0);
    }

    TEST_CASE("Tree: removing an item together with one inside it")
    {
        ui::TreeView view;
        ui::TreeItem& first = view.addItem("First");
        ui::TreeItem& inside = first.addItem("Inside");
        ui::TreeItem& deep = inside.addItem("Deep");
        ui::TreeItem& second = view.addItem("Second");
        second.addItem("Child");

        view.setSelected(&deep);
        view.removeItems({&deep, &first, &second.getChild(0)});
        CHECK(view.getItemCount() == 1);
        CHECK(&view.getItem(0) == &second);
        CHECK(second.getChildCount() == 0);
        CHECK(view.getSelected() == nullptr);
    }
} //namespace vlx::tests

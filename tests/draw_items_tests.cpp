#include "draw_items.hpp"
#include "translucent_draw.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <random>
#include <span>
#include <vector>

namespace vlx::tests
{
    constexpr uint64_t k_masked = uint64_t(1) << 63;
    constexpr uint64_t k_translucent = uint64_t(1) << 57;
    constexpr uint64_t k_ground = uint64_t(1) << 56;

    const engine::GeometryBuffer* getAnyGeometry()
    {
        static const int buffer = 0;
        return reinterpret_cast<const engine::GeometryBuffer*>(&buffer);
    }

    engine::DrawItem makeItem(uint32_t object, uint32_t mesh, uint64_t look = 0)
    {
        engine::DrawItem item;
        item.sortKey = look | (uint64_t(mesh) << 32);
        item.geometry = getAnyGeometry();
        item.firstIndex = mesh * 300;
        item.indexCount = 300;
        item.groups = {mesh * 2, 2};
        item.objectIndex = object;
        item.mesh = {mesh, 1};
        return item;
    }

    std::vector<engine::DrawItem> makeItems(uint32_t count)
    {
        std::vector<engine::DrawItem> items;

        for(uint32_t i = 0; i < count; ++i)
            items.push_back(makeItem(i, i % 5, i % 3 == 0 ? k_masked : 0));

        return items;
    }

    void checkTable(const engine::DrawItems& table, const std::vector<engine::DrawItem>& items)
    {
        const auto isAlive = [](const engine::DrawItem& item) { return item.geometry != nullptr; };

        REQUIRE(table.getInstances().size() == table.getItems().size());
        REQUIRE(table.getItems().size() % engine::DrawItems::k_itemsPerGroup == 0);
        REQUIRE(table.getGroups().size() == table.getItems().size() / engine::DrawItems::k_itemsPerGroup);

        std::vector<uint32_t> found;
        std::vector<uint32_t> itemsPerBatch(table.getBatches().size(), 0);
        std::vector<uint64_t> groupsPerBatch(table.getBatches().size(), 0);

        for(uint32_t slot = 0; slot < table.getItems().size(); ++slot)
        {
            const engine::DrawItems::Item& entry = table.getItems()[slot];

            if(entry.levelCount == 0)
                continue;

            const uint32_t object = table.getInstances()[slot].objectIndex;
            const auto item = std::ranges::find_if(items, [&](const engine::DrawItem& candidate) { return isAlive(candidate) && candidate.objectIndex == object; });

            REQUIRE(item != items.end());

            const engine::DrawItems::Group& group = table.getGroups()[slot / engine::DrawItems::k_itemsPerGroup];
            const engine::DrawBatch& batch = table.getBatches()[group.batch];

            CHECK(batch.masked == item->isMasked());
            CHECK(batch.program == item->program);
            CHECK(group.firstGroup == batch.firstItem / engine::DrawItems::k_itemsPerGroup);
            CHECK(table.getLevels()[entry.firstLevel].firstIndex == item->firstIndex);
            CHECK(table.getLevels()[entry.firstLevel].groups == item->groups);

            found.push_back(object);
            ++itemsPerBatch[group.batch];
            groupsPerBatch[group.batch] += item->groups.count;
        }

        std::ranges::sort(found);
        CHECK(std::ranges::adjacent_find(found) == found.end());
        CHECK(found.size() == static_cast<size_t>(std::ranges::count_if(items, isAlive)));

        for(size_t batch = 0; batch < table.getBatches().size(); ++batch)
        {
            CHECK(table.getBatches()[batch].itemCount == itemsPerBatch[batch]);
            CHECK(table.getBatches()[batch].triangleGroupCount == groupsPerBatch[batch]);
        }

        for(size_t group = 0; group < table.getGroups().size(); ++group)
        {
            const bool isLast = group + 1 == table.getGroups().size() || table.getGroups()[group + 1].batch != table.getGroups()[group].batch;
            CHECK((table.getGroups()[group].endsBatch == 1) == isLast);
        }
    }

    TEST_CASE("Draw items: a new table holds every item once")
    {
        const std::vector<engine::DrawItem> items = makeItems(500);

        engine::DrawItems table;
        table.rebuild(items);

        checkTable(table, items);
        CHECK(table.getBatches().size() == 2);
        CHECK(table.getLevels().size() == 10 / 2);
        CHECK(table.getChanges().everything);
        CHECK(table.getChanges().firstNewLevel == 0);

        table.forgetChanges();
        CHECK_FALSE(table.getChanges().everything);
        CHECK(table.getChanges().firstNewLevel == table.getLevels().size());
    }

    TEST_CASE("Draw items: every program gets its own group and an item can change its program")
    {
        const std::array<engine::ProgramId, 3> programs{engine::ProgramId{}, engine::ProgramId{0, 1}, engine::ProgramId{1, 1}};
        std::vector<engine::DrawItem> items = makeItems(300);

        for(uint32_t i = 0; i < items.size(); ++i)
            items[i].program = programs[i % 4 % 3];

        engine::DrawItems table;
        table.rebuild(items);
        checkTable(table, items);
        CHECK(table.getBatches().size() == 2 * programs.size());

        std::vector<uint32_t> changed;

        for(uint32_t i = 0; i < items.size(); i += 5)
        {
            table.remove(items, i);
            items[i].program = programs[i % 3];
            changed.push_back(i);
        }

        table.add(items, changed);
        checkTable(table, items);
        CHECK(table.getBatches().size() == 2 * programs.size());

        std::vector<engine::DrawItem> plain = makeItems(300);
        engine::DrawItems before;
        before.rebuild(plain);

        plain.push_back(makeItem(300, 0));
        plain.back().program = programs[1];
        engine::DrawItems after;
        after.rebuild(plain);
        checkTable(after, plain);

        for(uint32_t i = 0; i < 300; ++i)
            CHECK(before.getSlot(i) == after.getSlot(i));
    }

    TEST_CASE("Draw items: the ground gets its own group, because it draws with its own pipeline")
    {
        std::vector<engine::DrawItem> items;

        for(uint32_t i = 0; i < 100; ++i)
            items.push_back(makeItem(i, i % 5, i % 4 == 0 ? k_ground : 0));

        engine::DrawItems table;
        table.rebuild(items);
        checkTable(table, items);

        CHECK(table.getBatches().size() == 2);
        CHECK(std::ranges::count_if(table.getBatches(), [](const engine::DrawBatch& batch) { return batch.ground; }) == 1);

        for(uint32_t i = 0; i < items.size(); ++i)
        {
            const uint32_t group = table.getSlot(i) / engine::DrawItems::k_itemsPerGroup;
            CHECK(table.getBatches()[table.getGroups()[group].batch].ground == (i % 4 == 0));
        }
    }

    TEST_CASE("Draw items: a removed item leaves an empty place and the next item takes it")
    {
        std::vector<engine::DrawItem> items = makeItems(100);

        engine::DrawItems table;
        table.rebuild(items);
        table.forgetChanges();

        table.remove(items, 7);
        items[7] = {};
        checkTable(table, items);

        REQUIRE(table.getChanges().slots.size() == 1);
        const uint32_t slot = table.getChanges().slots.front();
        CHECK(table.getItems()[slot].levelCount == 0);

        items[7] = makeItem(7, 3);
        table.add(items, std::array<uint32_t, 1>{7});
        checkTable(table, items);

        CHECK(table.getChanges().slots.back() == slot);
        CHECK_FALSE(table.getChanges().everything);
    }

    TEST_CASE("Draw items: an empty batch has no geometry, because it may be gone")
    {
        std::vector<engine::DrawItem> items{makeItem(0, 1), makeItem(1, 2)};

        engine::DrawItems table;
        table.rebuild(items);
        table.remove(items, 0);

        REQUIRE(table.getBatches().size() == 1);
        CHECK(table.getBatches().front().findGeometry() == getAnyGeometry());

        table.remove(items, 1);
        CHECK(table.getBatches().front().itemCount == 0);
        CHECK(table.getBatches().front().findGeometry() == nullptr);
    }

    TEST_CASE("Draw items: a full batch and a new batch get room")
    {
        std::vector<engine::DrawItem> items = makeItems(64);

        engine::DrawItems table;
        table.rebuild(items);
        table.forgetChanges();

        std::vector<uint32_t> added;

        for(uint32_t i = 64; i < 400; ++i)
        {
            items.push_back(makeItem(i, i % 7, i % 2 == 0 ? k_translucent : k_masked | k_translucent));
            added.push_back(i);
        }

        table.add(items, added);
        checkTable(table, items);
        CHECK(table.getChanges().everything);
        CHECK(table.getChanges().firstNewLevel < table.getLevels().size());
    }

    TEST_CASE("Draw items: an item is found at its slot")
    {
        std::vector<engine::DrawItem> items = makeItems(200);

        engine::DrawItems table;
        table.rebuild(items);
        items.push_back(makeItem(200, 3, k_translucent));
        table.add(items, std::array{200u});

        for(uint32_t i = 0; i < items.size(); ++i)
            CHECK(table.getInstances()[table.getSlot(i)].objectIndex == i);
    }

    TEST_CASE("Draw items: a mesh section keeps its own bounds, and sections without them stay without")
    {
        const std::array<math::AABB, 2> bounds{{{{0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}}, {{1.0f, 0.0f, 0.0f}, {2.0f, 1.0f, 1.0f}}}};
        std::vector<engine::DrawItem> items = makeItems(10);

        for(uint32_t i = 0; i < 4; ++i)
        {
            items.push_back(makeItem(10 + i, 9));
            items.back().section = i % 2;
            items.back().ownBounds = &bounds[i % 2];
        }

        const auto checkBounds = [&](const engine::DrawItems& table)
        {
            CHECK(table.getOwnBounds().size() == 2);

            for(uint32_t i = 0; i < 10; ++i)
                CHECK(table.getItems()[table.getSlot(i)].ownBounds == engine::DrawItems::k_noBounds);

            for(uint32_t i = 10; i < 14; ++i)
            {
                const uint32_t own = table.getItems()[table.getSlot(i)].ownBounds;
                REQUIRE(own < 2);
                CHECK(table.getOwnBounds()[own].min == bounds[i % 2].min);
            }
        };

        engine::DrawItems whole;
        whole.rebuild(items);
        CHECK(whole.getChanges().firstNewBounds == 0);
        checkBounds(whole);

        engine::DrawItems grown;
        grown.rebuild(std::span(items).first(10));
        grown.forgetChanges();
        CHECK(grown.getOwnBounds().empty());

        grown.add(items, std::array{10u, 11u, 12u, 13u});
        CHECK(grown.getChanges().firstNewBounds == 0);
        checkBounds(grown);

        grown.forgetChanges();
        CHECK(grown.getChanges().firstNewBounds == 2);
    }

    TEST_CASE("Draw items: the simplest level that is still good enough")
    {
        const std::array<engine::SectionLevel, 2> levels{{{1000, 90, 0.1f}, {2000, 30, 0.5f}}};

        engine::DrawItem item = makeItem(0, 1);
        item.levels = levels.data();
        item.levelCount = 2;

        CHECK(item.chooseLevel(1.0f, 0.05f).indexCount == 300);
        CHECK(item.chooseLevel(1.0f, 0.2f).firstIndex == 1000);
        CHECK(item.chooseLevel(1.0f, 0.6f).firstIndex == 2000);
        CHECK(item.chooseLevel(3.0f, 0.6f).firstIndex == 1000);
        CHECK(item.chooseLevel(1.0f, -1.0f).firstIndex == 300);

        item.errorScale = 0.5f;
        CHECK(item.chooseLevel(1.0f, 0.06f).firstIndex == 1000);
    }

    TEST_CASE("Translucent draws: from far to near, and always in the same order")
    {
        const auto makeDraw = [](uint32_t instance, float distance, float centerDistance)
        {
            engine::TranslucentDraw draw;
            draw.instance = instance;
            draw.distance = distance;
            draw.centerDistance = centerDistance;
            return draw;
        };

        std::vector<engine::TranslucentDraw> draws{makeDraw(4, 0.0f, 2.0f), makeDraw(3, 5.0f, 12.0f), makeDraw(2, 0.0f, 2.0f), makeDraw(1, 9.0f, 9.0f), makeDraw(0, 0.0f, 3.0f)};
        std::ranges::sort(draws, [](const engine::TranslucentDraw& a, const engine::TranslucentDraw& b) { return a.isBehind(b); });

        std::vector<uint32_t> order;

        for(const engine::TranslucentDraw& draw : draws)
            order.push_back(draw.instance);

        CHECK(order == std::vector<uint32_t>{1, 3, 0, 2, 4});
    }

    TEST_CASE("Draw items: a table with few items left is wasteful until it is built again")
    {
        std::vector<engine::DrawItem> items = makeItems(5000);

        engine::DrawItems table;
        table.rebuild(items);
        CHECK_FALSE(table.isWasteful());

        for(uint32_t i = 100; i < items.size(); ++i)
        {
            table.remove(items, i);
            items[i] = {};
        }

        CHECK(table.isWasteful());

        table.rebuild(items);
        checkTable(table, items);
        CHECK_FALSE(table.isWasteful());
        CHECK(table.getChanges().slots.empty());
    }

    TEST_CASE("Draw items: many rounds of adding and removing keep the table right")
    {
        std::mt19937 random(5);
        std::vector<engine::DrawItem> items = makeItems(300);

        engine::DrawItems table;
        table.rebuild(items);

        for(int round = 0; round < 60; ++round)
        {
            std::vector<uint32_t> added;

            for(uint32_t i = 0; i < items.size(); ++i)
            {
                if(items[i].geometry && random() % 4 == 0)
                {
                    table.remove(items, i);
                    items[i] = {};
                }
                else if(!items[i].geometry && random() % 3 == 0)
                {
                    items[i] = makeItem(i, random() % 9, random() % 2 == 0 ? k_masked : 0);
                    added.push_back(i);
                }
            }

            for(uint32_t i = 0; i < random() % 20; ++i)
            {
                added.push_back(static_cast<uint32_t>(items.size()));
                items.push_back(makeItem(added.back(), random() % 9));
            }

            table.add(items, added);
            checkTable(table, items);
            table.forgetChanges();
        }
    }
} //namespace vlx::tests

#include "draw_items.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <random>
#include <vector>

namespace vlx::tests
{
    constexpr uint64_t k_masked = uint64_t(1) << 63;
    constexpr uint64_t k_transparent = uint64_t(1) << 57;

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

    TEST_CASE("Draw items: a full batch and a new batch get room")
    {
        std::vector<engine::DrawItem> items = makeItems(64);

        engine::DrawItems table;
        table.rebuild(items);
        table.forgetChanges();

        std::vector<uint32_t> added;

        for(uint32_t i = 64; i < 400; ++i)
        {
            items.push_back(makeItem(i, i % 7, i % 2 == 0 ? k_transparent : k_masked | k_transparent));
            added.push_back(i);
        }

        table.add(items, added);
        checkTable(table, items);
        CHECK(table.getChanges().everything);
        CHECK(table.getChanges().firstNewLevel < table.getLevels().size());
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

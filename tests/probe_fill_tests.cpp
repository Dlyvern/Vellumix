#include "probe_block.hpp"
#include "probe_cache.hpp"
#include "probe_fill.hpp"
#include "probe_grids.hpp"
#include "probe_index.hpp"
#include "probe_photo.hpp"
#include "scene_look.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include "glm/gtc/packing.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace vlx::tests
{
    using engine::ProbeBlock;
    using engine::ProbeCache;
    using engine::ProbeCell;
    using engine::ProbeFill;
    using engine::ProbeGrids;
    using engine::ProbeIndex;
    using engine::ProbeWish;
    using engine::SceneLook;

    static constexpr uint32_t k_detail = 8;
    static constexpr float k_spacing = 1.0f;
    static constexpr float k_wideSpacing = 4.0f;
    static constexpr double k_startTime = 1000.0;

    static const math::AABB k_hall{math::Vec3(0.5f), math::Vec3(20.5f, 12.5f, 20.5f)};
    static const math::Vec3 k_besideWall(3.0f, 2.0f, 3.0f);
    static const math::AABB k_farRoom{math::Vec3(60.5f, 0.5f, 0.5f), math::Vec3(70.5f, 6.5f, 10.5f)};

    static std::vector<uint32_t> photograph(const std::vector<math::AABB>& rooms, const math::Vec3& position)
    {
        const std::vector<math::Vec3> directions = engine::ProbePhoto::makeDirections(k_detail);
        std::vector<uint32_t> words(directions.size() * 2, 0);

        const auto room = std::ranges::find_if(rooms, [&position](const math::AABB& candidate) { return math::contains(candidate, position); });

        for(size_t texel = 0; texel < directions.size(); ++texel)
        {
            float distance = -1.0f;

            if(room != rooms.end())
            {
                distance = std::numeric_limits<float>::max();

                for(int axis = 0; axis < 3; ++axis)
                {
                    const float way = directions[texel][axis];
                    const float wall = way > 0.0f ? room->max[axis] : room->min[axis];
                    distance = way != 0.0f ? std::min(distance, (wall - position[axis]) / way) : distance;
                }
            }

            words[directions.size() + (directions.size() + texel) / 2] |= static_cast<uint32_t>(glm::packHalf1x16(distance)) << (texel % 2 * 16);
        }

        return words;
    }

    static SceneLook makeScene(const std::vector<math::AABB>& rooms)
    {
        std::vector<SceneLook::Object> objects;

        for(const math::AABB& room : rooms)
            objects.push_back({objects.size(), {room.min - 0.1f, room.max + 0.1f}});

        return SceneLook(std::move(objects));
    }

    static ProbeCache makeCache()
    {
        ProbeCache cache;
        cache.setLimit(std::numeric_limits<uint64_t>::max());
        return cache;
    }

    static size_t walk(ProbeFill& fill, ProbeCache& cache, const std::vector<math::AABB>& rooms)
    {
        constexpr size_t k_tooManyPhotos = 20'000;

        size_t photos = 0;
        std::vector<ProbeFill::Place> places;

        while(fill.hasWork())
        {
            REQUIRE(photos < k_tooManyPhotos);
            fill.take(16, cache, nullptr, places);

            for(const ProbeFill::Place& place : places)
            {
                const std::vector<uint32_t> words = photograph(rooms, place.position);
                fill.explore(place.position, words);
                ++photos;

                if(fill.isWanted(place.cell))
                    cache.store(place.cell, place.position, 0.0, fill.makeUseTime(), words);
            }
        }

        return photos;
    }

    TEST_CASE("Light probe fill: every place next to a surface is filled, empty air and solid ground are not")
    {
        const std::vector rooms{k_hall};
        ProbeCache cache = makeCache();
        ProbeFill fill;

        fill.start(math::Vec3(5.0f), {k_spacing}, k_detail, makeScene(rooms), k_startTime);
        walk(fill, cache, rooms);

        size_t missing = 0;

        for(int32_t a = 1; a <= 20; ++a)
        {
            for(int32_t b = 1; b <= 20; ++b)
            {
                for(const int32_t side : {0, 1})
                {
                    missing += cache.contains({0, {a, side, b}}) ? 0 : 1;
                    missing += cache.contains({0, {a, 12 + side, b}}) ? 0 : 1;
                    missing += b > 12 || cache.contains({0, {side, b, a}}) ? 0 : 1;
                    missing += b > 12 || cache.contains({0, {20 + side, b, a}}) ? 0 : 1;
                }
            }
        }

        CHECK(missing == 0);
        CHECK_FALSE(cache.contains({0, {10, 6, 10}}));
        CHECK_FALSE(cache.contains({0, {10, -2, 10}}));
        CHECK_FALSE(cache.contains({0, {10, 15, 10}}));
    }

    TEST_CASE("Light probe fill: a wall close to a grid line fills the places on both sides of that line")
    {
        const std::vector rooms{math::AABB{math::Vec3(0.9f), math::Vec3(10.1f)}};
        ProbeCache cache = makeCache();
        ProbeFill fill;

        fill.start(math::Vec3(3.0f), {k_spacing}, k_detail, SceneLook(), k_startTime);
        walk(fill, cache, rooms);

        for(const int32_t besideWall : {0, 1, 2, 9, 10, 11})
            CHECK(cache.contains({0, {besideWall, 5, 5}}));

        for(const int32_t away : {-1, 3, 8, 12})
            CHECK_FALSE(cache.contains({0, {away, 5, 5}}));
    }

    TEST_CASE("Light probe fill: the nearest places come first")
    {
        const std::vector rooms{k_hall};
        const math::Vec3& viewer = k_besideWall;
        ProbeCache cache = makeCache();
        ProbeFill fill;
        std::vector<ProbeFill::Place> places;

        fill.start(viewer, {k_spacing}, k_detail, SceneLook(), k_startTime);
        fill.take(1, cache, nullptr, places);
        REQUIRE(places.size() == 1);
        CHECK(places.front().cell == ProbeCell{0, {3, 2, 3}});

        fill.explore(places.front().position, photograph(rooms, places.front().position));
        fill.take(200, cache, nullptr, places);
        REQUIRE(places.size() == 200);

        CHECK(std::ranges::is_sorted(places, {}, [&viewer](const ProbeFill::Place& place) { return math::length(math::Vec3(place.cell.cell) - viewer); }));
    }

    TEST_CASE("Light probe fill: a closed room somewhere else is found through the objects of the scene")
    {
        const std::vector rooms{k_hall, k_farRoom};
        const ProbeCell besideFarWall{0, {61, 3, 5}};

        for(const bool knowsFarRoom : {false, true})
        {
            ProbeCache cache = makeCache();
            ProbeFill fill;

            fill.start(math::Vec3(5.0f), {k_spacing, k_wideSpacing}, k_detail, makeScene(knowsFarRoom ? rooms : std::vector{k_hall}), k_startTime);
            walk(fill, cache, rooms);

            CHECK(cache.contains({0, {1, 3, 5}}));
            CHECK(cache.contains(besideFarWall) == knowsFarRoom);
        }
    }

    TEST_CASE("Light probe fill: places that have photos already are not taken again, but lead further")
    {
        const std::vector rooms{k_hall};
        ProbeCache cache = makeCache();
        ProbeFill fill;

        fill.start(k_besideWall, {k_spacing}, k_detail, SceneLook(), k_startTime);
        const size_t firstPhotos = walk(fill, cache, rooms);
        const uint32_t firstCount = cache.getCount();
        CHECK(firstPhotos >= firstCount);

        const math::AABB changed{math::Vec3(14.0f, 0.0f, 14.0f), math::Vec3(18.0f, 3.0f, 18.0f)};
        const std::vector<ProbeCache::Pictures> pictures = cache.forget(changed, k_spacing);
        const uint32_t forgotten = firstCount - cache.getCount();
        REQUIRE(forgotten > 0);
        CHECK(pictures.size() == forgotten);
        CHECK(std::ranges::all_of(pictures, [&](const ProbeCache::Pictures& taken) { return taken.words && taken.cell.isInside(changed, k_spacing); }));

        constexpr double k_laterTime = k_startTime + 60.0;
        fill.start(k_besideWall, {k_spacing}, k_detail, SceneLook(), k_laterTime);
        const size_t secondPhotos = walk(fill, cache, rooms);

        CHECK(cache.getCount() == firstCount);
        CHECK(secondPhotos <= forgotten + 1);
        cache.setLimit(cache.getMemoryBytes());
        CHECK_FALSE(cache.makeRoom(1, k_startTime, true));
        CHECK(cache.getCount() == firstCount);
    }

    TEST_CASE("Light probe fill: places lost on the way are asked for again, until that brings nothing new")
    {
        const std::vector rooms{k_hall};
        ProbeCache cache = makeCache();
        ProbeFill fill;

        fill.start(k_besideWall, {k_spacing}, k_detail, SceneLook(), k_startTime);
        walk(fill, cache, rooms);

        const uint32_t count = cache.getCount();
        CHECK(fill.getFoundCount() == count);

        cache.forget({math::Vec3(0.0f), math::Vec3(4.0f)}, k_spacing);
        const uint32_t lost = count - cache.getCount();
        REQUIRE(lost > 0);

        CHECK(fill.startAgain(cache, nullptr));
        CHECK(fill.getWaitingCount() == lost);

        std::vector<ProbeFill::Place> places;
        fill.take(lost, cache, nullptr, places);
        CHECK(places.size() == lost);
        CHECK_FALSE(fill.hasWork());

        fill.giveBack(places);
        CHECK(fill.getWaitingCount() == lost);
        fill.take(lost, cache, nullptr, places);

        CHECK_FALSE(fill.startAgain(cache, nullptr));
    }

    TEST_CASE("Light probe fill: when the memory ends, old blocks leave and everything filled just now stays")
    {
        constexpr int32_t k_blocks = 10;
        const std::vector<uint32_t> words = photograph({k_hall}, math::Vec3(5.0f));
        ProbeCache cache = makeCache();

        for(int32_t x = 0; x < k_blocks; ++x)
            cache.store({0, {x * ProbeBlock::k_side, 1, 0}}, math::Vec3(0.0f), x, x, words);

        const uint64_t bytes = cache.getMemoryBytes() / k_blocks;
        cache.setLimit(bytes * k_blocks);

        ProbeFill fill;
        fill.start(math::Vec3(5.0f), {k_spacing}, k_detail, SceneLook(), k_startTime);

        int32_t filled = 0;

        for(; filled < 2 * k_blocks && cache.makeRoom(bytes, fill.getUseTime(), true); ++filled)
        {
            cache.store({0, {filled * ProbeBlock::k_side, 0, 20}}, math::Vec3(0.0f), k_startTime, fill.makeUseTime(), words);

            if(filled == 0)
            {
                CHECK_FALSE(cache.contains({0, {0, 1, 0}}));
                CHECK(cache.contains({0, {ProbeBlock::k_side, 1, 0}}));
            }
        }

        CHECK(filled == k_blocks);
        CHECK(cache.getCount() == k_blocks);
        CHECK(cache.contains({0, {0, 0, 20}}));
        CHECK(cache.contains({0, {(k_blocks - 1) * ProbeBlock::k_side, 0, 20}}));
    }

    TEST_CASE("Light probe fill: places on the disk are not photographed again, the fill asks for their blocks and goes on")
    {
        const std::vector rooms{k_hall};
        ProbeCache onDisk = makeCache();
        ProbeFill fill;
        fill.start(k_besideWall, {k_spacing}, k_detail, SceneLook(), k_startTime);
        walk(fill, onDisk, rooms);

        const std::vector<ProbeCell> filled = fill.findFilled(onDisk, nullptr);
        ProbeIndex saved({k_spacing, k_detail}, SceneLook());

        for(const ProbeCell& cell : filled)
        {
            const ProbeBlock block = ProbeBlock::of(cell);
            saved.set(block, {.photos = onDisk.getPhotos(block)});
        }

        ProbeCache cache = makeCache();
        std::vector<ProbeFill::Place> places;
        std::vector<ProbeWish> wishes;
        size_t photos = 0;
        fill.start(k_besideWall, {k_spacing}, k_detail, SceneLook(), k_startTime);

        for(int round = 0; round < 1000 && fill.hasWork(); ++round)
        {
            fill.take(16, cache, &saved, places);
            photos += places.size();

            for(const ProbeFill::Place& place : places)
                fill.explore(place.position, photograph(rooms, place.position));

            wishes.clear();
            fill.addWishes(wishes);

            for(const ProbeWish& wish : wishes)
            {
                std::vector<ProbeCache::Pictures> loaded;

                for(uint32_t i = 0; i < ProbeBlock::k_placeCount; ++i)
                {
                    if(const ProbeCache::Pictures* pictures = onDisk.find(wish.block.getCell(i)))
                        loaded.push_back(*pictures);
                }

                cache.add(wish.block, std::move(loaded), k_startTime);
            }
        }

        CHECK_FALSE(fill.hasWork());
        CHECK(photos <= 1);
        CHECK(fill.getFoundCount() == filled.size());
        CHECK(fill.findFilled(makeCache(), &saved).size() == filled.size());
        CHECK_FALSE(fill.startAgain(makeCache(), &saved));
    }

    TEST_CASE("Light probe fill: a place whose file turns out to be damaged is photographed after all")
    {
        const ProbeCell cell{0, {3, 2, 3}};
        ProbeCache empty = makeCache();
        ProbeIndex saved({k_spacing, k_detail}, SceneLook());
        engine::ProbePlaces photos;
        photos.set(ProbeBlock::getIndex(cell));
        saved.set(ProbeBlock::of(cell), {.photos = photos});

        ProbeFill fill;
        std::vector<ProbeFill::Place> places;
        fill.start(k_besideWall, {k_spacing}, k_detail, SceneLook(), k_startTime);
        fill.take(1, empty, &saved, places);
        CHECK(places.empty());
        CHECK(fill.hasWork());

        saved.set(ProbeBlock::of(cell), {});
        fill.take(1, empty, &saved, places);
        REQUIRE(places.size() == 1);
        CHECK(places.front().cell == cell);
    }

    TEST_CASE("Light probes: a place on the disk waits for its file, a place that nobody saved looks at once")
    {
        constexpr math::IVec3 k_count(4);

        ProbeGrids grids;
        grids.reset(k_count, k_spacing, true);
        grids.follow(math::Vec3(0.0f), true);

        ProbeIndex saved({k_spacing, k_detail}, SceneLook());
        engine::ProbePlaces photos;
        photos.set(ProbeBlock::getIndex({0, {1, 1, 1}}));
        saved.set({0, {0, 0, 0}}, {.photos = photos});
        saved.set({0, {1, 0, 0}}, {.photos = photos});
        saved.set({0, {5, 0, 0}}, {.photos = photos});

        ProbeCache cache = makeCache();
        std::vector<uint32_t> looks;
        std::vector<uint32_t> restores;
        const uint32_t waiting = *grids.find({0, {1, 1, 1}});

        grids.choosePictures(1000, 1000, math::Vec3(0.0f), 1.0, 0.0, cache, &saved, looks, restores);
        CHECK(looks.size() == grids.getProbeCount() - 1);
        CHECK(std::ranges::count(looks, waiting) == 0);
        CHECK(restores.empty());
        CHECK(grids.isWaitingForFiles());

        std::vector<ProbeWish> wishes;
        grids.addWishes(math::Vec3(0.0f), wishes);
        REQUIRE(wishes.size() == 1);
        CHECK(wishes.front().block == ProbeBlock{0, {0, 0, 0}});

        grids.addWishesAhead(math::Vec3(0.0f), saved, wishes);
        REQUIRE(wishes.size() == 2);
        CHECK(wishes.back().block == ProbeBlock{0, {1, 0, 0}});

        cache.store({0, {1, 1, 1}}, math::Vec3(1.0f), 1.0, 1.0, std::vector<uint32_t>(4, 1));
        grids.choosePictures(1000, 1000, math::Vec3(0.0f), 1.0, 0.0, cache, &saved, looks, restores);
        CHECK(restores == std::vector{waiting});
        CHECK_FALSE(grids.isWaitingForFiles());

        cache.clear();
        grids.choosePictures(1000, 1000, math::Vec3(0.0f), 1.0, 0.0, cache, nullptr, looks, restores);
        CHECK(std::ranges::count(looks, waiting) == 1);
    }
} //namespace vlx::tests

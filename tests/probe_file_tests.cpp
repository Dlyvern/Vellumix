#include "engine/assets/texture_data.hpp"

#include "probe_block.hpp"
#include "probe_cache.hpp"
#include "probe_light.hpp"
#include "scene_look.hpp"

#include "vellumix/math/math.hpp"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

namespace vlx::tests
{
    using engine::ProbeBlock;
    using engine::ProbeCache;
    using engine::ProbeCell;
    using engine::ProbeLight;
    using engine::ProbeLighting;
    using engine::SceneLook;

    static SceneLook::Object makeObject(uint64_t look, const math::Vec3& position)
    {
        const math::AABB mesh{math::Vec3(-0.5f), math::Vec3(0.5f)};
        const math::Mat4 model = math::translate(math::Mat4(1.0f), position);
        return {SceneLook::addPlace(look, model, mesh), math::transform(mesh, model)};
    }

    TEST_CASE("Light probe file: only objects that changed are different")
    {
        const SceneLook saved({makeObject(1, {0.0f, 0.0f, 0.0f}), makeObject(1, {5.0f, 0.0f, 0.0f}), makeObject(2, {9.0f, 0.0f, 0.0f})});

        const SceneLook sameInOtherOrder({makeObject(2, {9.0f, 0.0f, 0.0f}), makeObject(1, {5.00001f, 0.0f, 0.0f}), makeObject(1, {0.0f, 0.0f, 0.0f})});
        CHECK(saved.findDifferences(sameInOtherOrder).empty());
        CHECK(saved == sameInOtherOrder);

        const SceneLook moved({makeObject(1, {0.0f, 0.0f, 0.0f}), makeObject(1, {5.0f, 3.0f, 0.0f}), makeObject(2, {9.0f, 0.0f, 0.0f})});
        const std::vector<math::AABB> areas = saved.findDifferences(moved);
        REQUIRE(areas.size() == 2);
        CHECK(math::center(areas[0]).x == doctest::Approx(5.0f));
        CHECK(math::center(areas[1]).x == doctest::Approx(5.0f));
        CHECK(math::center(math::merge(areas[0], areas[1])).y == doctest::Approx(1.5f));

        const SceneLook twice({makeObject(1, {0.0f, 0.0f, 0.0f}), makeObject(1, {0.0f, 0.0f, 0.0f}), makeObject(1, {5.0f, 0.0f, 0.0f}), makeObject(2, {9.0f, 0.0f, 0.0f})});
        CHECK(saved.findDifferences(twice).size() == 1);
        CHECK_FALSE(saved == twice);
    }

    TEST_CASE("Light probe memory: read places never replace newer ones, and blocks leave as a whole")
    {
        constexpr double k_always = std::numeric_limits<double>::max();
        const std::vector<uint32_t> words(1000, 99);
        const ProbeBlock block{0, {0, 0, 0}};
        const ProbeCell newer{0, {1, 2, 3}};

        ProbeCache cache;
        cache.setLimit(std::numeric_limits<uint64_t>::max());
        cache.store(newer, math::Vec3(1.0f), 50.0, 50.0, words);

        std::vector<ProbeCache::Pictures> read;

        for(uint32_t i = 0; i < ProbeBlock::k_placeCount; ++i)
            read.push_back({.cell = block.getCell(i), .position = math::Vec3(1.0f), .words = std::make_shared<const std::vector<uint32_t>>(1000, 10)});

        cache.add(block, std::move(read), 60.0);
        CHECK(cache.getCount() == ProbeBlock::k_placeCount);
        CHECK(cache.getPhotos(block).all());
        CHECK(cache.getMemoryBytes(block) == cache.getMemoryBytes());
        CHECK(cache.find(newer)->words->front() == 99);
        CHECK(cache.find(block.getCell(0))->words->front() == 10);

        cache.setLimit(cache.getMemoryBytes() + 200'000);
        CHECK(cache.getCount() == ProbeBlock::k_placeCount);

        cache.store({0, {20, 0, 0}}, math::Vec3(2.0f), 61.0, 61.0, words);
        CHECK(cache.getCount() == ProbeBlock::k_placeCount + 1);
        CHECK_FALSE(cache.makeRoom(400'000, 60.0, true));
        CHECK_FALSE(cache.makeRoom(400'000, k_always, false));
        CHECK(cache.makeRoom(400'000, 60.5, true));
        CHECK(cache.getCount() == 1);
        CHECK(cache.contains({0, {20, 0, 0}}));
    }

    TEST_CASE("Light probe memory: only what changed after a save has to be saved again")
    {
        constexpr double k_always = std::numeric_limits<double>::max();
        const std::vector<uint32_t> words(100, 1);
        const ProbeCell cell{0, {1, 2, 3}};
        const ProbeBlock block = ProbeBlock::of(cell);
        const ProbeLighting lighting;

        ProbeCache cache;
        cache.setLimit(std::numeric_limits<uint64_t>::max());
        cache.store(cell, math::Vec3(1.0f), 5.0, 5.0, words);
        CHECK(cache.findChanged(4.0).empty());
        REQUIRE(cache.findChanged(5.0).size() == 1);

        ProbeCache::Changes changes = cache.startWriting(block, lighting);
        REQUIRE(changes.places.size() == 1);
        cache.setLimit(cache.getMemoryBytes());
        CHECK_FALSE(cache.makeRoom(1, k_always, true));
        CHECK(cache.contains(cell));
        cache.setLimit(std::numeric_limits<uint64_t>::max());
        cache.finishWriting(changes, false);
        CHECK(cache.findChanged(k_always).size() == 1);

        changes = cache.startWriting(block, lighting);
        cache.finishWriting(changes, true);
        CHECK(cache.findChanged(k_always).empty());

        cache.store(cell, math::Vec3(1.0f), 6.0, 6.0, words);
        CHECK(cache.findChanged(k_always).empty());

        cache.store(cell, math::Vec3(1.0f), 7.0, 7.0, std::vector<uint32_t>(100, 2));
        changes = cache.startWriting(block, lighting);
        cache.store(cell, math::Vec3(1.0f), 8.0, 8.0, std::vector<uint32_t>(100, 3));
        cache.finishWriting(changes, true);
        CHECK(cache.findChanged(k_always).size() == 1);

        cache.finishWriting(cache.startWriting(block, lighting), true);
        cache.storeLight(cell, math::Vec3(1.0f), ProbeLight(), 9.0, false);
        changes = cache.startWriting(block, lighting);
        REQUIRE(changes.places.size() == 1);
        CHECK_FALSE(changes.places.front().words.get());
        CHECK(changes.places.front().light.get());

        ProbeLighting evening;
        evening.sunIlluminance = math::Vec3(500.0f);
        cache.finishWriting(changes, false);
        CHECK(cache.startWriting(block, evening).places.empty());
        CHECK(cache.findChanged(k_always).empty());
    }

    TEST_CASE("Textures: the small levels alone say what a texture looks like")
    {
        engine::assets::TextureData texture{.width = 64, .height = 64};

        for(uint32_t side = 64; side > 0; side /= 2)
        {
            const uint64_t size = uint64_t(side) * side;
            texture.mipmaps.push_back({side, side, 1, texture.bytes.size(), size});
            texture.bytes.resize(texture.bytes.size() + size, static_cast<std::byte>(side));
        }

        const uint64_t look = engine::assets::makeLookChecksum(texture);

        engine::assets::TextureData small = texture;
        engine::assets::removeLargeLevels(small, 32);
        small.bytes.erase(small.bytes.begin(), small.bytes.begin() + 64 * 64);
        CHECK(engine::assets::makeLookChecksum(small) == look);

        texture.bytes.back() = std::byte{200};
        CHECK(engine::assets::makeLookChecksum(texture) != look);
    }
} //namespace vlx::tests

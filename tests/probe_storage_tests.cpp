#include "test_folder.hpp"

#include "engine/assets/asset_id.hpp"
#include "engine/streaming/file_streamer.hpp"

#include "probe_block.hpp"
#include "probe_cache.hpp"
#include "probe_faces.hpp"
#include "probe_file.hpp"
#include "probe_fill_result.hpp"
#include "probe_index.hpp"
#include "probe_light.hpp"
#include "probe_storage.hpp"
#include "scene_look.hpp"
#include "world_look.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <doctest/doctest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

namespace vlx::tests
{
    using engine::ProbeBlock;
    using engine::ProbeCache;
    using engine::ProbeCell;
    using engine::ProbeFile;
    using engine::ProbeIndex;
    using engine::ProbeKind;
    using engine::ProbeLight;
    using engine::ProbeLighting;
    using engine::ProbeStorage;
    using engine::ProbeWish;
    using engine::SceneLook;

    static constexpr uint32_t k_detail = 8;
    static constexpr size_t k_words = size_t(2) * engine::k_probeFacesX * engine::k_probeFacesY * k_detail * k_detail;
    static constexpr uint64_t k_noLimit = std::numeric_limits<uint64_t>::max();
    static constexpr double k_allChanges = std::numeric_limits<double>::max();
    static constexpr engine::assets::AssetId k_scene{1};
    static constexpr engine::assets::AssetId k_otherScene{2};
    static constexpr ProbeKind k_kind{.spacing = 1.5f, .detail = k_detail};

    static constexpr ProbeCell k_first{0, {1, 2, 3}};
    static constexpr ProbeCell k_neighbour{0, {2, 2, 3}};
    static constexpr ProbeCell k_alsoNear{0, {5, 2, 3}};
    static constexpr ProbeCell k_inOtherBlock{0, {-1, 2, 3}};
    static constexpr ProbeCell k_coarse{1, {40, 0, -2}};

    static math::Vec3 getPosition(const ProbeCell& cell)
    {
        return math::Vec3(cell.cell) * ProbeCell::getSpacing(cell.grid, k_kind.spacing) + 0.25f;
    }

    static math::AABB getAreaAround(const ProbeCell& cell)
    {
        return {getPosition(cell) - 0.3f, getPosition(cell) + 0.3f};
    }

    static void changeByte(const std::filesystem::path& path)
    {
        constexpr std::streamoff k_place = 200;

        std::fstream file(path, std::ios::in | std::ios::out | std::ios::binary);
        file.seekg(k_place);
        const char byte = static_cast<char>(file.get());
        file.seekp(k_place);
        file.put(static_cast<char>(byte ^ 1));
    }

    class SavedScene
    {
    public:
        SavedScene() : file(folder.getPath(), k_scene)
        {
            open();
        }

        void open(uint64_t limit = k_noLimit)
        {
            storage.reset();
            cache.clear();
            cache.setLimit(limit);
            storage = std::make_unique<ProbeStorage>(streamer, threadPool, file);
            storage->open();
            waitUntil([this] { return !storage->isOpening(); });
        }

        void photograph(const ProbeCell& cell, uint32_t word)
        {
            time += 1.0;
            cache.store(cell, getPosition(cell), time, time, std::vector<uint32_t>(k_words, word));
        }

        void light(const ProbeCell& cell, uint32_t word)
        {
            ProbeLight light{.lighting = lighting};
            light.words.fill(word);
            time += 1.0;
            cache.storeLight(cell, getPosition(cell), light, time, storage->findIndex(kind) && storage->findIndex(kind)->contains(cell));
        }

        void forget(const math::AABB& area)
        {
            cache.forget(area, kind.spacing);
            storage->forget(area);
        }

        void startSaving()
        {
            storage->save(kind, lighting, look, cache, k_allChanges);
        }

        void save()
        {
            startSaving();
            finishSaving();
        }

        void finishSaving()
        {
            waitUntil([this] { return !storage->isWriting(); });
        }

        void load(const std::vector<ProbeCell>& cells, bool keepsNew = true, int rounds = 60)
        {
            std::vector<ProbeWish> wishes;

            for(const ProbeCell& cell : cells)
                wishes.push_back({ProbeBlock::of(cell), static_cast<float>(wishes.size())});

            for(int round = 0; round < rounds; ++round)
            {
                time += 1.0;
                storage->update(&cache);
                storage->load(kind, cache, wishes, {.maxBytes = k_noLimit, .keepsNew = keepsNew}, time);
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        }

        uint32_t findWord(const ProbeCell& cell) const
        {
            const ProbeCache::Pictures* pictures = cache.find(cell);
            return pictures ? pictures->words->front() : 0;
        }

        uint32_t findLight(const ProbeCell& cell) const
        {
            const ProbeCache::Pictures* pictures = cache.find(cell);
            return pictures && pictures->light ? pictures->light->words.front() : 0;
        }

        const ProbeIndex& getIndex() const
        {
            const ProbeIndex* index = storage->findIndex(kind);
            REQUIRE(index);
            return *index;
        }

        std::filesystem::path getPhotoPath(const ProbeCell& cell) const
        {
            return file.getPhotoPath(kind, ProbeBlock::of(cell));
        }

        void waitUntil(const std::function<bool()>& isDone)
        {
            const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(20);

            while(!isDone() && std::chrono::steady_clock::now() < end)
            {
                storage->update(&cache);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }

            REQUIRE(isDone());
        }

        TestFolder folder;
        core::ThreadPool threadPool{2};
        engine::FileStreamer streamer{2};
        ProbeFile file;
        ProbeKind kind{k_kind};
        ProbeLighting lighting;
        engine::WorldLook look{SceneLook({{7, {math::Vec3(1.0f), math::Vec3(2.0f)}}})};
        ProbeCache cache;
        std::unique_ptr<ProbeStorage> storage;
        double time{0.0};
    };

    TEST_CASE("Light probe blocks: every place has one block and one number in it, also at negative places")
    {
        for(const math::IVec3& place : {math::IVec3(0), math::IVec3(7), math::IVec3(8), math::IVec3(-1), math::IVec3(-8, 3, -9)})
        {
            const ProbeCell cell{1, place};
            const ProbeBlock block = ProbeBlock::of(cell);
            CHECK(ProbeBlock::getIndex(cell) < ProbeBlock::k_placeCount);
            CHECK(block.getCell(ProbeBlock::getIndex(cell)) == cell);
            CHECK(math::contains(block.getBounds(1.5f), math::Vec3(place) * 6.0f));
        }

        CHECK(ProbeBlock::of({0, {-1, 0, 7}}) == ProbeBlock{0, {-1, 0, 0}});
        CHECK(ProbeBlock{0, {0, 0, 0}}.getDistance(math::Vec3(5.0f), 1.0f) == 0.0f);
        CHECK(ProbeBlock{0, {0, 0, 0}}.getDistance(math::Vec3(17.5f, 5.0f, 5.0f), 1.0f) == doctest::Approx(10.0f));
    }

    TEST_CASE("Light probe storage: photos and light come back after the scene is opened again")
    {
        SavedScene scene;
        CHECK_FALSE(scene.storage->findIndex(k_kind));

        scene.photograph(k_first, 10);
        scene.photograph(k_inOtherBlock, 20);
        scene.photograph(k_coarse, 30);
        scene.light(k_first, 70);
        scene.save();
        CHECK(scene.getIndex().getPhotoCount() == 3);

        scene.open();
        CHECK(scene.cache.getCount() == 0);
        CHECK(scene.getIndex().getPhotoCount() == 3);
        CHECK(scene.getIndex().getScene() == scene.look);
        CHECK(scene.getIndex().contains(k_coarse));
        CHECK_FALSE(scene.getIndex().contains(k_neighbour));

        scene.load({k_first, k_coarse});
        CHECK(scene.findWord(k_first) == 10);
        CHECK(scene.findLight(k_first) == 70);
        CHECK(scene.findWord(k_coarse) == 30);
        CHECK(scene.findLight(k_coarse) == 0);
        CHECK(scene.cache.find(k_first)->position == getPosition(k_first));
        CHECK_FALSE(scene.cache.contains(k_inOtherBlock));
        CHECK(scene.cache.getNewBytes() == 0);
    }

    TEST_CASE("Light probe storage: it remembers every cell of the scene on its own")
    {
        const SceneLook cell({{9, {math::Vec3(200.0f), math::Vec3(201.0f)}}});

        SavedScene scene;
        scene.look = engine::WorldLook(SceneLook({{7, {math::Vec3(1.0f), math::Vec3(2.0f)}}}), {{{1, 1}, cell}, {{2, 1}, SceneLook()}, {{3, -1}, std::nullopt}});
        scene.photograph(k_first, 10);
        scene.save();

        scene.open();
        CHECK(scene.getIndex().getScene() == scene.look);
        CHECK(scene.getIndex().getScene().getCells().at({1, 1}) == cell);
        CHECK_FALSE(scene.getIndex().getScene().getCells().at({3, -1}).has_value());
    }

    TEST_CASE("Light probe storage: one new photo writes only its own block and keeps the places around it")
    {
        SavedScene scene;
        scene.photograph(k_first, 10);
        scene.photograph(k_inOtherBlock, 20);
        scene.light(k_first, 70);
        scene.save();

        const auto otherTime = std::filesystem::last_write_time(scene.getPhotoPath(k_inOtherBlock));
        const auto indexTime = std::filesystem::last_write_time(scene.file.getIndexPath());

        scene.save();
        CHECK(std::filesystem::last_write_time(scene.file.getIndexPath()) == indexTime);

        scene.open();
        scene.photograph(k_neighbour, 11);
        scene.light(k_inOtherBlock, 80);
        scene.save();
        CHECK(std::filesystem::last_write_time(scene.getPhotoPath(k_inOtherBlock)) == otherTime);
        CHECK(scene.getIndex().getPhotoCount() == 3);

        scene.open();
        scene.load({k_first, k_inOtherBlock});
        CHECK(scene.findWord(k_first) == 10);
        CHECK(scene.findLight(k_first) == 70);
        CHECK(scene.findWord(k_neighbour) == 11);
        CHECK(scene.findWord(k_inOtherBlock) == 20);
        CHECK(scene.findLight(k_inOtherBlock) == 80);
    }

    TEST_CASE("Light probe storage: forgotten places do not come back, and neither does their light")
    {
        SavedScene scene;
        scene.photograph(k_first, 10);
        scene.photograph(k_inOtherBlock, 20);
        scene.photograph(k_alsoNear, 30);
        scene.light(k_first, 70);
        scene.light(k_alsoNear, 71);
        scene.save();

        scene.forget(getAreaAround(k_first));
        CHECK_FALSE(scene.getIndex().contains(k_first));
        CHECK(scene.getIndex().contains(k_inOtherBlock));
        CHECK(scene.getIndex().contains(k_alsoNear));

        scene.photograph(k_first, 12);
        scene.save();
        scene.open();
        scene.load({k_first, k_inOtherBlock});
        CHECK(scene.findWord(k_first) == 12);
        CHECK(scene.findLight(k_first) == 0);
        CHECK(scene.findWord(k_alsoNear) == 30);
        CHECK(scene.findLight(k_alsoNear) == 71);
        CHECK(scene.findWord(k_inOtherBlock) == 20);
    }

    TEST_CASE("Light probe storage: what is forgotten while it is being saved does not count as saved")
    {
        SavedScene scene;
        scene.photograph(k_first, 10);
        scene.photograph(k_inOtherBlock, 20);
        scene.startSaving();
        scene.forget(getAreaAround(k_first));
        scene.finishSaving();
        CHECK_FALSE(scene.getIndex().contains(k_first));
        CHECK(scene.getIndex().contains(k_inOtherBlock));

        scene.photograph(k_first, 11);
        scene.startSaving();
        scene.storage->update(&scene.cache);
        scene.forget(getAreaAround(k_first));
        scene.finishSaving();
        CHECK_FALSE(scene.getIndex().contains(k_first));

        scene.open();
        CHECK_FALSE(scene.getIndex().contains(k_first));
        CHECK(scene.getIndex().contains(k_inOtherBlock));
    }

    TEST_CASE("Light probe storage: a damaged file costs only its own block, damaged light only the light")
    {
        SavedScene scene;
        scene.photograph(k_first, 10);
        scene.photograph(k_inOtherBlock, 20);
        scene.photograph(k_coarse, 30);
        scene.light(k_coarse, 70);
        scene.save();

        changeByte(scene.getPhotoPath(k_first));
        changeByte(scene.file.getLightPath(k_kind, ProbeBlock::of(k_coarse)));

        scene.open();
        CHECK(scene.getIndex().contains(k_first));
        scene.load({k_first, k_inOtherBlock, k_coarse});
        CHECK_FALSE(scene.getIndex().contains(k_first));
        CHECK_FALSE(scene.cache.contains(k_first));
        CHECK(scene.findWord(k_inOtherBlock) == 20);
        CHECK(scene.findWord(k_coarse) == 30);
        CHECK(scene.findLight(k_coarse) == 0);

        changeByte(scene.file.getIndexPath());
        scene.open();
        CHECK_FALSE(scene.storage->findIndex(k_kind));
    }

    TEST_CASE("Light probe storage: only the light of the sun that shines now is saved")
    {
        SavedScene scene;
        scene.lighting.sunIlluminance = math::Vec3(1000.0f);
        scene.photograph(k_first, 10);
        scene.photograph(k_neighbour, 20);
        scene.light(k_first, 70);
        scene.save();

        scene.lighting.sunIlluminance = math::Vec3(200.0f);
        scene.light(k_neighbour, 80);
        scene.save();

        scene.open();
        scene.load({k_first});
        CHECK(scene.findLight(k_first) == 0);
        CHECK(scene.findLight(k_neighbour) == 80);
        CHECK(scene.cache.find(k_neighbour)->light->lighting.isSimilar(scene.lighting));
    }

    TEST_CASE("Light probe storage: the light of a place whose photo is only on the disk is saved too")
    {
        SavedScene scene;
        scene.photograph(k_first, 10);
        scene.save();
        scene.open();

        scene.light(k_first, 70);
        scene.light(k_neighbour, 80);
        CHECK(scene.cache.getCount() == 0);
        scene.save();
        CHECK(scene.getIndex().getPhotoCount() == 1);

        scene.open();
        scene.load({k_first});
        CHECK(scene.findWord(k_first) == 10);
        CHECK(scene.findLight(k_first) == 70);
    }

    TEST_CASE("Light probe storage: with little memory only the nearest blocks are loaded, and new photos are never lost for them")
    {
        constexpr int32_t k_blocks = 6;

        SavedScene scene;
        std::vector<ProbeCell> cells;

        for(int32_t x = 0; x < k_blocks; ++x)
        {
            cells.push_back({0, {x * ProbeBlock::k_side, 0, 0}});
            scene.photograph(cells.back(), 10 + x);
        }

        const uint64_t threeBlocks = scene.cache.getMemoryBytes() / k_blocks * 3 + 1000;
        scene.save();

        scene.open(threeBlocks);
        scene.load(cells);

        for(int round = 0; round < 40; ++round)
        {
            scene.load(cells, true, 1);
            CHECK(scene.cache.getCount() == 3);
            CHECK(scene.findWord(cells[0]) == 10);
            CHECK(scene.findWord(cells[1]) == 11);
            CHECK(scene.findWord(cells[2]) == 12);
        }

        scene.load({cells[4], cells[5]});
        CHECK(scene.findWord(cells[4]) == 14);
        CHECK(scene.findWord(cells[5]) == 15);
        CHECK(scene.cache.getMemoryBytes() <= threeBlocks);

        const ProbeCell fresh{0, {-100, 0, 0}};
        scene.photograph(fresh, 99);
        scene.load({cells[0], cells[1], cells[2], cells[3]});
        CHECK(scene.findWord(fresh) == 99);
        CHECK(scene.findWord(cells[0]) == 10);
        CHECK(scene.findWord(cells[1]) == 11);
        CHECK(scene.findWord(cells[2]) == 0);
        CHECK_FALSE(scene.cache.makeRoom(threeBlocks, k_allChanges, false));
        CHECK(scene.findWord(fresh) == 99);
    }

    TEST_CASE("Light probe storage: while walking the saved light around the camera is more important than new photos far behind")
    {
        SavedScene scene;
        const std::vector<ProbeCell> cells{k_first, k_inOtherBlock};
        scene.photograph(cells[0], 10);
        scene.photograph(cells[1], 20);
        const uint64_t twoBlocks = scene.cache.getMemoryBytes() + 1000;
        scene.save();

        scene.open(twoBlocks);
        const ProbeCell farBehind{0, {-100, 0, 0}};
        scene.photograph(farBehind, 98);
        scene.photograph({0, {-120, 0, 0}}, 99);

        scene.load(cells, true);
        CHECK(scene.findWord(farBehind) == 98);

        scene.load(cells, false);
        CHECK(scene.findWord(cells[0]) == 10);
        CHECK(scene.findWord(cells[1]) == 20);
        CHECK_FALSE(scene.cache.contains(farBehind));
        CHECK(scene.cache.getMemoryBytes() <= twoBlocks);
    }

    TEST_CASE("Light probe storage: photos of another spacing are not used and leave with the next save")
    {
        SavedScene scene;
        scene.photograph(k_first, 10);
        scene.photograph(k_coarse, 20);
        scene.save();
        const std::filesystem::path oldFile = scene.getPhotoPath(k_coarse);
        REQUIRE(std::filesystem::exists(oldFile));

        scene.open();
        scene.kind.spacing = 2.0f;
        CHECK_FALSE(scene.storage->findIndex(scene.kind));
        scene.load({k_first});
        CHECK(scene.cache.getCount() == 0);

        scene.photograph(k_first, 11);
        scene.save();
        CHECK(scene.getIndex().getPhotoCount() == 1);
        CHECK_FALSE(std::filesystem::exists(oldFile));

        scene.open();
        scene.load({k_first});
        CHECK(scene.findWord(k_first) == 11);
    }

    TEST_CASE("Light probe storage: Save As takes everything along, also what is only on the disk")
    {
        SavedScene scene;
        const ProbeFile original = scene.file;
        scene.photograph(k_first, 10);
        scene.save();
        scene.open();

        scene.file = ProbeFile(scene.folder.getPath(), k_otherScene);
        scene.photograph(k_coarse, 20);
        scene.storage->moveTo(scene.file);
        scene.save();
        CHECK(original.readIndex()->getPhotoCount() == 1);

        scene.open();
        scene.load({k_first, k_coarse});
        CHECK(scene.findWord(k_first) == 10);
        CHECK(scene.findWord(k_coarse) == 20);
    }

    TEST_CASE("Light probe storage: the list of a finished fill is saved after its photos, and Save As takes it along")
    {
        SavedScene scene;
        scene.photograph(k_first, 10);
        scene.photograph(k_coarse, 20);
        scene.startSaving();

        engine::ProbeFillResult fill{.kind = scene.kind, .scene = scene.look.flatten()};
        fill.add(std::array{k_first, k_coarse});
        scene.storage->saveFill(fill);
        CHECK(scene.storage->isWriting());
        scene.finishSaving();

        const std::optional<engine::ProbeFillResult> saved = scene.file.readFill();
        REQUIRE(saved);
        CHECK(saved->kind == scene.kind);
        CHECK(saved->scene == scene.look.flatten());
        CHECK(saved->getPlaceCount() == 2);
        CHECK(saved->countMissing(scene.getIndex()) == 0);

        scene.forget(getAreaAround(k_first));
        CHECK(saved->countMissing(scene.getIndex()) == 1);

        const ProbeFile copy(scene.folder.getPath(), k_otherScene);
        scene.storage->moveTo(copy);
        scene.save();
        REQUIRE(copy.readFill());
        CHECK(copy.readFill()->getPlaceCount() == 2);
    }

    TEST_CASE("Light probe storage: closing a scene finishes what is still being saved")
    {
        constexpr int32_t k_blocks = 20;

        SavedScene scene;

        for(int32_t x = 0; x < k_blocks; ++x)
            scene.photograph({0, {x * ProbeBlock::k_side, 0, 0}}, 10 + x);

        scene.startSaving();
        scene.open();
        CHECK(scene.getIndex().getPhotoCount() == k_blocks);
    }

    TEST_CASE("Light probe storage: folders of deleted scenes and files of the old format are removed")
    {
        SavedScene scene;
        scene.photograph(k_first, 10);
        scene.save();

        const ProbeFile deleted(scene.folder.getPath(), k_otherScene);
        REQUIRE(deleted.writeIndex(scene.getIndex()));
        const std::filesystem::path oldPhotos = scene.folder.write("probes/" + k_scene.toString() + ".vlxprobes", "old");
        const std::filesystem::path oldLight = scene.folder.write("probes/" + k_scene.toString() + ".vlxlight", "old");

        CHECK(ProbeFile::removeOutdated(scene.folder.getPath(), {k_scene}) >= 3);
        CHECK_FALSE(std::filesystem::exists(deleted.getFolder()));
        CHECK_FALSE(std::filesystem::exists(oldPhotos));
        CHECK_FALSE(std::filesystem::exists(oldLight));

        scene.open();
        scene.load({k_first});
        CHECK(scene.findWord(k_first) == 10);
    }
} //namespace vlx::tests

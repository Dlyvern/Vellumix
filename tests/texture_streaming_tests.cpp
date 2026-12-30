#include "test_folder.hpp"
#include "test_textures.hpp"

#include "engine/assets/model_data.hpp"
#include "engine/assets/texture_data.hpp"
#include "engine/camera.hpp"
#include "engine/texture_needs.hpp"

#include "assets/dds_loader.hpp"
#include "assets/texture_cache.hpp"
#include "assets/texture_compressor.hpp"
#include "assets/texture_density.hpp"
#include "assets/texture_file.hpp"
#include "assets/texture_source.hpp"
#include "texture_levels.hpp"
#include "texture_viewer.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <vector>

namespace vlx::tests
{
    using namespace engine;
    using namespace std::chrono_literals;

    static void addRectangle(assets::MeshData& mesh, float size, math::Vec2 uv)
    {
        const auto first = static_cast<uint32_t>(mesh.vertices.size());

        for(const math::Vec2 corner : {math::Vec2(0.0f, 0.0f), math::Vec2(1.0f, 0.0f), math::Vec2(1.0f, 1.0f), math::Vec2(0.0f, 1.0f)})
        {
            assets::MeshVertex& vertex = mesh.vertices.emplace_back();
            vertex.position = math::Vec3(corner.x * size, 0.0f, corner.y * size);
            vertex.uv = corner * uv;
        }

        for(const uint32_t index : {0u, 1u, 2u, 0u, 2u, 3u})
            mesh.indices.push_back(first + index);
    }

    static float measureDensity(assets::MeshData mesh)
    {
        mesh.parts = {{.indexOffset = 0, .indexCount = static_cast<uint32_t>(mesh.indices.size())}};
        assets::TextureDensity::measure(mesh);
        return mesh.parts.front().textureDensity;
    }

    static TextureLevels::Texture makeLevels(TextureLevels::Clock::time_point now)
    {
        TextureLevels::Texture texture;
        texture.bytes = {1000, 250, 60, 15};
        texture.shorterSide = 1024;
        texture.coarsest = 3;
        texture.kept = 3;
        texture.wanted = 3;
        texture.lastNeeded = now;
        return texture;
    }

    static TextureNeed makeNeed(float texelsPerPixel, bool isVisible = true)
    {
        return {texelsPerPixel / 1024.0f, 1.0f, isVisible};
    }

    static std::vector<std::byte> readPlace(const FilePlace& place)
    {
        std::ifstream stream(place.path, std::ios::binary);
        std::vector<std::byte> bytes(place.size);
        stream.seekg(static_cast<std::streamoff>(place.offset));
        stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        CHECK(stream.gcount() == static_cast<std::streamsize>(bytes.size()));
        return bytes;
    }

    static void checkParts(const assets::TextureFile& file, const assets::TextureData& whole)
    {
        REQUIRE(file.layout.mipmaps.size() == whole.mipmaps.size());
        CHECK(file.getBytes(0) == whole.bytes.size());

        for(uint32_t level = 0; level < whole.mipmaps.size(); ++level)
        {
            const std::optional<assets::TextureData> part = file.unpack(level, readPlace(file.getPlace(level)));
            REQUIRE(part);
            CHECK(part->format == whole.format);
            CHECK(part->width == whole.mipmaps[level].width);
            CHECK(part->height == whole.mipmaps[level].height);
            CHECK(part->mipmaps.size() == whole.mipmaps.size() - level);
            CHECK(part->mipmaps.front().offset == 0);
            CHECK(std::ranges::equal(part->bytes, std::span(whole.bytes).subspan(whole.mipmaps[level].offset)));
        }
    }

    TEST_CASE("Texture streaming: the density is how often a texture repeats on one metre")
    {
        assets::MeshData even;
        addRectangle(even, 2.0f, {4.0f, 4.0f});
        CHECK(measureDensity(even) == doctest::Approx(2.0f));

        assets::MeshData stretched;
        addRectangle(stretched, 2.0f, {4.0f, 1.0f});
        CHECK(measureDensity(stretched) == doctest::Approx(0.5f));

        assets::MeshData tiny;
        addRectangle(tiny, 0.00002f, {1.0f, 1.0f});
        CHECK(measureDensity(tiny) == doctest::Approx(50000.0f));
    }

    TEST_CASE("Texture streaming: a small stretched corner does not decide, a large one does")
    {
        assets::MeshData mesh;
        addRectangle(mesh, 10.0f, {20.0f, 20.0f});
        addRectangle(mesh, 0.5f, {0.1f, 0.1f});
        CHECK(measureDensity(mesh) == doctest::Approx(2.0f));

        addRectangle(mesh, 5.0f, {1.0f, 1.0f});
        CHECK(measureDensity(mesh) == doctest::Approx(0.2f));
    }

    TEST_CASE("Texture streaming: triangles with one texture position or no surface")
    {
        assets::MeshData onePosition;
        addRectangle(onePosition, 1.0f, {0.0f, 0.0f});
        CHECK(measureDensity(onePosition) == 0.0f);

        assets::MeshData flat;
        addRectangle(flat, 0.0f, {1.0f, 1.0f});
        CHECK(measureDensity(flat) == 0.0f);

        addRectangle(flat, 1.0f, {3.0f, 3.0f});
        CHECK(measureDensity(flat) == doctest::Approx(3.0f));
        CHECK(measureDensity({}) == 0.0f);
    }

    TEST_CASE("Texture streaming: the level is the sharpest one that a pixel can show")
    {
        const TextureLevels::Texture texture = makeLevels({});

        CHECK(TextureLevels::findLevel(texture, makeNeed(0.0f)) == 0);
        CHECK(TextureLevels::findLevel(texture, makeNeed(0.5f)) == 0);
        CHECK(TextureLevels::findLevel(texture, makeNeed(1.9f)) == 0);
        CHECK(TextureLevels::findLevel(texture, makeNeed(2.1f)) == 1);
        CHECK(TextureLevels::findLevel(texture, makeNeed(4.1f)) == 2);
        CHECK(TextureLevels::findLevel(texture, makeNeed(1000.0f)) == 3);
        CHECK(TextureLevels::findLevel(texture, {}) == 3);

        TextureLevels::Texture limited = texture;
        limited.finest = 1;
        CHECK(TextureLevels::findLevel(limited, makeNeed(0.0f)) == 1);
    }

    TEST_CASE("Texture streaming: sharper at once, softer only after ten seconds")
    {
        const TextureLevels::Clock::time_point start{1h};
        TextureLevels::Texture texture = makeLevels(start);

        TextureLevels::setNeed(texture, makeNeed(1.0f), start);
        CHECK(texture.kept == 0);

        TextureLevels::setNeed(texture, makeNeed(5.0f), start + 9s);
        CHECK(texture.needed == 2);
        CHECK(texture.kept == 0);

        TextureLevels::setNeed(texture, makeNeed(1.0f), start + 9s);
        TextureLevels::setNeed(texture, makeNeed(5.0f), start + 18s);
        CHECK(texture.kept == 0);

        TextureLevels::setNeed(texture, makeNeed(5.0f), start + 20s);
        CHECK(texture.kept == 2);

        TextureLevels::setNeed(texture, {}, start + 40s);
        CHECK(texture.kept == 3);
    }

    TEST_CASE("Texture streaming: with enough memory every texture gets what it needs")
    {
        const TextureLevels::Clock::time_point now{1h};
        std::array textures{makeLevels(now), makeLevels(now)};
        TextureLevels::setNeed(textures[0], makeNeed(1.0f), now);
        TextureLevels::setNeed(textures[1], makeNeed(2.1f), now);

        TextureLevels::choose(textures, 1250, now);
        CHECK(textures[0].wanted == 0);
        CHECK(textures[1].wanted == 1);
        CHECK(TextureLevels::getWantedBytes(textures) == 1250);
    }

    TEST_CASE("Texture streaming: when memory is full, spare detail goes first, then hidden textures, then everything")
    {
        const TextureLevels::Clock::time_point start{1h};
        const TextureLevels::Clock::time_point now = start + 5s;
        std::array textures{makeLevels(start), makeLevels(start), makeLevels(start)};

        TextureLevels::setNeed(textures[0], makeNeed(1.0f), now);
        TextureLevels::setNeed(textures[1], makeNeed(1.0f, false), now);
        TextureLevels::setNeed(textures[2], makeNeed(1.0f), start);
        TextureLevels::setNeed(textures[2], makeNeed(2.1f), now);

        const auto choose = [&](uint64_t limit)
        {
            TextureLevels::choose(textures, limit, now);
            return std::array{textures[0].wanted, textures[1].wanted, textures[2].wanted};
        };

        CHECK(choose(3000) == std::array{0u, 0u, 0u});
        CHECK(choose(2250) == std::array{0u, 0u, 1u});
        CHECK(choose(1500) == std::array{0u, 1u, 1u});
        CHECK(choose(1310) == std::array{0u, 2u, 1u});
        CHECK(choose(600) == std::array{1u, 3u, 1u});
        CHECK(choose(0) == std::array{3u, 3u, 3u});
    }

    TEST_CASE("Texture streaming: a texture without a smaller choice keeps its size, far away and with full memory")
    {
        const TextureLevels::Clock::time_point start{1h};
        std::array textures{makeLevels(start), makeLevels(start)};
        textures[0].coarsest = 0;

        TextureLevels::setNeed(textures[0], {}, start);
        TextureLevels::setNeed(textures[1], makeNeed(1.0f), start);
        CHECK(textures[0].kept == 0);

        TextureLevels::setNeed(textures[0], {}, start + 60s);
        CHECK(textures[0].kept == 0);

        TextureLevels::choose(textures, 0, start + 60s);
        CHECK(textures[0].wanted == 0);
        CHECK(textures[1].wanted == 3);
    }

    TEST_CASE("Texture streaming: the sharpest need of a round counts, a new round starts empty")
    {
        const MaterialId first{0, 0};
        const MaterialId second{3, 0};

        TextureNeeds needs;
        needs.add(first, {0.5f, 20.0f, false});
        needs.add(first, {0.2f, 30.0f, true});
        CHECK_FALSE(needs.get(first).isNeeded());

        needs.finishRound();
        CHECK(needs.getRound() == 1);
        CHECK(needs.get(first).uvPerPixel == 0.2f);
        CHECK(needs.get(first).distance == 20.0f);
        CHECK(needs.get(first).isVisible);
        CHECK_FALSE(needs.get(second).isNeeded());

        needs.add(second, {0.1f, 1.0f, true});
        needs.finishRound();
        CHECK_FALSE(needs.get(first).isNeeded());
        CHECK(needs.get(second).isNeeded());
    }

    TEST_CASE("Texture streaming: far things need less, more pixels need more")
    {
        const math::AABB box{math::Vec3(-1.0f, -1.0f, -11.0f), math::Vec3(1.0f, 1.0f, -9.0f)};
        const math::AABB behind{math::Vec3(-1.0f, -1.0f, 29.0f), math::Vec3(1.0f, 1.0f, 31.0f)};
        const math::AABB around{math::Vec3(-50.0f), math::Vec3(50.0f)};

        Camera camera;
        camera.setPosition(math::Vec3(0.0f));

        TextureViewer viewer;
        viewer.update(camera, {1920, 1080}, 0.0f);
        CHECK(viewer.getDistance(box) == doctest::Approx(9.0f));
        CHECK(viewer.getDistance(behind) == doctest::Approx(29.0f));
        CHECK(viewer.getDistance(around) == 0.0f);
        CHECK(viewer.sees(box));
        CHECK_FALSE(viewer.sees(behind));

        const float metres = viewer.getMetresPerPixel(10.0f);
        CHECK(metres < 10.0f * 2.0f * std::tan(math::radians(30.0f)) / 1080.0f);
        CHECK(viewer.getMetresPerPixel(20.0f) == doctest::Approx(2.0f * metres));
        CHECK(viewer.getMetresPerPixel(0.0f) == 0.0f);

        viewer.update(camera, {3840, 2160}, 0.0f);
        CHECK(viewer.getMetresPerPixel(10.0f) == doctest::Approx(metres * 0.5f));

        viewer.update(camera, {960, 540}, -1.0f);
        CHECK(viewer.getMetresPerPixel(10.0f) == doctest::Approx(metres));

        camera.setProjectionMode(Camera::ProjectionMode::Orthographic);
        camera.setOrthographicSize(10.8f);
        viewer.update(camera, {1920, 1080}, 0.0f);
        CHECK(viewer.getMetresPerPixel(10.0f) == doctest::Approx(0.01f));
        CHECK(viewer.getMetresPerPixel(1000.0f) == doctest::Approx(0.01f));
    }

    TEST_CASE("Texture streaming: a moving camera asks early, a jump does not")
    {
        const math::AABB box{math::Vec3(-1.0f, -1.0f, -101.0f), math::Vec3(1.0f, 1.0f, -100.0f)};

        Camera camera;
        camera.setPosition(math::Vec3(0.0f));

        TextureViewer viewer;
        viewer.update(camera, {1920, 1080}, 0.0f);
        CHECK(viewer.getDistance(box) == doctest::Approx(100.0f));

        camera.setPosition(math::Vec3(0.0f, 0.0f, -1.0f));
        viewer.update(camera, {1920, 1080}, 0.0f);
        CHECK(viewer.getDistance(box) < 98.0f);

        TextureViewer jumping;
        camera.setPosition(math::Vec3(0.0f));
        jumping.update(camera, {1920, 1080}, 0.0f);
        camera.setPosition(math::Vec3(0.0f, 0.0f, -50.0f));
        jumping.update(camera, {1920, 1080}, 0.0f);
        CHECK(jumping.getDistance(box) == doctest::Approx(50.0f));
    }

    TEST_CASE("Texture streaming: every level of a saved texture can be read on its own")
    {
        const TestFolder folder;
        const std::filesystem::path source = writeTga(folder.getPath() / "picture.tga", 64, std::vector<TestPixel>(64 * 64, {200, 100, 50, 255}));

        const assets::TextureCache cache(folder.getPath() / "cache", folder.getPath());
        const std::optional<assets::TextureCacheKey> key = cache.makeKey({source, {}}, {});
        REQUIRE(key);
        CHECK_FALSE(cache.find(*key));

        assets::TextureData whole;
        whole.format = key->format;
        whole.width = 64;
        whole.height = 64;
        whole.mipmaps = assets::TextureCompressor::getMipmaps(whole.format, whole.width, whole.height);

        for(size_t i = 0; i < whole.mipmaps.back().offset + whole.mipmaps.back().size; ++i)
            whole.bytes.push_back(static_cast<std::byte>(i * 7 % 251));

        REQUIRE(cache.save(*key, whole));

        const std::optional<assets::TextureFile> file = cache.find(*key);
        REQUIRE(file);
        checkParts(*file, whole);
        CHECK(file->findLevel(64) == 0);
        CHECK(file->findLevel(63) == 1);
        CHECK(file->findLevel(16) == 2);
        CHECK(file->findLevel(0) == whole.mipmaps.size() - 1);
        CHECK(file->findLevel(assets::k_fullSize) == 0);
        CHECK_FALSE(file->unpack(0, {}));
    }

    TEST_CASE("Texture streaming: a DDS file is read in parts too, and never after somebody changed it")
    {
        const TestFolder folder;
        const std::filesystem::path path = writeFlatNormal(folder.getPath() / "flat.dds", 100, 32, 4);

        assets::TextureData whole;
        REQUIRE(assets::loadDds(path, whole));

        const std::optional<assets::TextureFile> file = assets::findDds(path);
        REQUIRE(file);
        checkParts(*file, whole);

        const std::vector<std::byte> bytes = readPlace(file->getPlace(1));
        writeFlatNormal(path, 100, 64, 4);
        CHECK_FALSE(file->unpack(1, bytes));

        CHECK_FALSE(assets::findDds(folder.getPath() / "missing.dds"));
        CHECK_FALSE(assets::findDds(folder.write("broken.dds", "no texture")));
        CHECK_FALSE(assets::findDds(writeFlatNormal(folder.getPath() / "picture.png", 64, 64, 4)));
    }
} //namespace vlx::tests

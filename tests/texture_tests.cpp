#include "test_folder.hpp"
#include "test_textures.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/texture_data.hpp"
#include "engine/assets/texture_import.hpp"
#include "engine/assets/texture_picture.hpp"

#include "assets/imported_texture.hpp"
#include "assets/texture_cache.hpp"
#include "assets/texture_compressor.hpp"
#include "assets/texture_source.hpp"

#include "vellumix/gpu/texture_tiling.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using namespace engine::assets;

    using Pixel = TextureCompressor::Pixel;
    using Channels = TextureSource::Channels;

    static const std::filesystem::path k_none;

    static Pixel getPixel(const std::vector<uint8_t>& bytes, size_t index)
    {
        const size_t first = index * sizeof(Pixel);
        return {bytes.at(first), bytes.at(first + 1), bytes.at(first + 2), bytes.at(first + 3)};
    }

    static std::vector<Pixel> combine(const Channels& channels, uint32_t width, uint32_t height)
    {
        TextureData texture;
        REQUIRE(TextureSource{{}, channels}.load(texture));
        CHECK(texture.width == width);
        CHECK(texture.height == height);
        CHECK(texture.format == gpu::Format::RGBA8Unorm);
        REQUIRE(texture.bytes.size() == size_t{width} * height * sizeof(Pixel));

        std::vector<Pixel> pixels;

        for(size_t i = 0; i < texture.bytes.size(); i += sizeof(Pixel))
            pixels.push_back({static_cast<uint8_t>(texture.bytes[i]), static_cast<uint8_t>(texture.bytes[i + 1]), static_cast<uint8_t>(texture.bytes[i + 2]), static_cast<uint8_t>(texture.bytes[i + 3])});

        return pixels;
    }

    TEST_CASE("Textures: a small picture keeps the shape, the colors and the real size")
    {
        constexpr uint8_t k_width = 64;
        constexpr size_t k_pixels = 64 * 32;

        const TestFolder folder;
        std::vector<Pixel> pixels(k_pixels);

        for(size_t i = 0; i < k_pixels; ++i)
            pixels[i] = i % k_width < k_width / 2 ? Pixel{255, 0, 0, 100} : Pixel{0, 255, 0, 100};

        TexturePicture picture;
        REQUIRE(loadTexturePicture(writeTga(folder.getPath() / "halves.tga", k_width, pixels), 16, picture));
        CHECK(picture.width == 16);
        CHECK(picture.height == 8);
        CHECK(picture.sourceWidth == 64);
        CHECK(picture.sourceHeight == 32);
        REQUIRE(picture.pixels.size() == 16 * 8 * sizeof(Pixel));
        CHECK(getPixel(picture.pixels, 0) == Pixel{255, 0, 0, 255});
        CHECK(getPixel(picture.pixels, 15) == Pixel{0, 255, 0, 255});

        const TexturePicture small = shrinkPicture(picture, 4);
        CHECK(small.width == 4);
        CHECK(small.height == 2);
        CHECK(small.sourceWidth == 64);
        CHECK(getPixel(small.pixels, 7) == Pixel{0, 255, 0, 255});

        CHECK_FALSE(loadTexturePicture(folder.write("broken.png", "no picture"), 16, picture));
        CHECK_FALSE(loadTexturePicture(folder.getPath() / "missing.png", 16, picture));
        CHECK(picture.width == 16);
    }

    TEST_CASE("Textures: a compressed normal texture is shown in blue")
    {
        const TestFolder folder;

        TexturePicture picture;
        REQUIRE(loadTexturePicture(writeFlatNormal(folder.getPath() / "flat.dds"), 72, picture));
        CHECK(picture.width == 4);
        CHECK(picture.height == 4);

        for(size_t i = 0; i < 16; ++i)
            CHECK(getPixel(picture.pixels, i) == Pixel{128, 128, 255, 255});
    }

    TEST_CASE("Textures: three textures become one")
    {
        const TestFolder folder;
        const std::filesystem::path occlusion = writeTga(folder.getPath() / "occlusion.tga", 1, {{10, 10, 10, 255}});
        const std::filesystem::path packed = writeTga(folder.getPath() / "packed.tga", 1, {{20, 30, 40, 255}});
        const std::filesystem::path lost = folder.getPath() / "lost.tga";

        CHECK(combine({occlusion, packed, packed}, 1, 1) == std::vector<Pixel>{{10, 30, 40, 255}});
        CHECK(combine({packed, occlusion, occlusion}, 1, 1) == std::vector<Pixel>{{20, 10, 10, 255}});
        CHECK(combine({k_none, packed, k_none}, 1, 1) == std::vector<Pixel>{{255, 30, 255, 255}});
        CHECK(combine({occlusion, lost, lost}, 1, 1) == std::vector<Pixel>{{10, 128, 0, 255}});
        CHECK(combine({lost, {}, packed}, 1, 1) == std::vector<Pixel>{{255, 255, 40, 255}});

        TextureData texture;
        CHECK_FALSE(TextureSource{{}, Channels{lost, {}, lost}}.load(texture));
        CHECK_FALSE(TextureSource{{}, Channels{}}.load(texture));
        CHECK(texture.bytes.empty());

        CHECK(TextureSource{{}, Channels{packed, {}, packed}}.getFiles() == std::vector{packed});
        CHECK(TextureSource{packed, {}}.getFiles() == std::vector{packed});
    }

    TEST_CASE("Textures: the largest texture decides the size of the combined one")
    {
        const TestFolder folder;
        const std::filesystem::path wide = writeTga(folder.getPath() / "wide.tga", 4, std::vector<Pixel>(4, {50, 50, 50, 255}));
        const std::filesystem::path narrow = writeTga(folder.getPath() / "narrow.tga", 2, {{0, 0, 0, 255}, {200, 200, 200, 255}});
        const std::filesystem::path normal = writeFlatNormal(folder.getPath() / "flat.dds");

        CHECK(combine({wide, narrow, {}}, 4, 1) == std::vector<Pixel>{{50, 50, 255, 255}, {50, 50, 255, 255}, {50, 150, 255, 255}, {50, 150, 255, 255}});
        CHECK(combine({narrow, wide, {}}, 4, 1) == std::vector<Pixel>{{50, 50, 255, 255}, {50, 50, 255, 255}, {150, 50, 255, 255}, {150, 50, 255, 255}});
        CHECK(combine({wide, normal, {}}, 4, 4) == std::vector<Pixel>(16, {50, 128, 255, 255}));
    }

    TEST_CASE("Textures: a combined texture is kept until one of its files changes")
    {
        const TestFolder folder;
        const std::filesystem::path assets = folder.getPath() / "assets";
        const std::filesystem::path rough = writeTga(assets / "rough.tga", 1, {{10, 20, 30, 255}});
        const std::filesystem::path metal = writeTga(assets / "maps/metal.tga", 1, {{40, 50, 60, 255}});
        const std::filesystem::path outside = writeTga(folder.getPath() / "outside.tga", 1, {{70, 80, 90, 255}});

        const TextureCache cache(folder.getPath() / "cache", assets);
        const TextureImport settings{.compressed = false};
        const auto makeKey = [&](const Channels& channels) { return cache.makeKey({{}, channels}, settings); };

        const std::optional<TextureCacheKey> key = makeKey({k_none, rough, metal});
        REQUIRE(key);
        CHECK(makeKey({k_none, rough, metal}) == key);
        CHECK(makeKey({k_none, metal, rough}) != key);
        CHECK(makeKey({rough, {}, metal}) != key);
        CHECK(makeKey({rough, rough, metal}) != key);
        CHECK_FALSE(makeKey({k_none, rough, outside}));
        CHECK_FALSE(makeKey({k_none, rough, assets / "lost.tga"}));

        TextureData combined;
        REQUIRE(TextureSource{{}, Channels{k_none, rough, metal}}.load(combined));
        REQUIRE(cache.save(*key, TextureCompressor(settings).convert(combined)));

        TextureData loaded;
        REQUIRE(cache.load(*key, loaded));
        CHECK(loaded.bytes == combined.bytes);
        CHECK(cache.removeOutdated() == 0);

        const std::filesystem::file_time_type time = std::filesystem::last_write_time(metal);
        std::filesystem::last_write_time(metal, time + std::chrono::minutes(1));
        CHECK(makeKey({k_none, rough, metal}) != key);
        std::filesystem::last_write_time(metal, time);
        CHECK(makeKey({k_none, rough, metal}) == key);

        writeTga(metal, 2, {{40, 50, 60, 255}, {40, 50, 60, 255}});
        const std::optional<TextureCacheKey> changed = makeKey({k_none, rough, metal});
        REQUIRE(changed);
        CHECK(changed != key);
        CHECK_FALSE(cache.load(*changed, loaded));

        std::filesystem::remove(metal);
        CHECK(cache.removeOutdated() == 1);
        CHECK(cache.removeOutdated() == 0);
    }

    TEST_CASE("Textures: flip green turns only the green part around, in every mipmap")
    {
        constexpr uint32_t k_side = 4;

        TextureData image{gpu::Format::RGBA8Unorm, k_side, k_side};
        image.mipmaps = TextureCompressor::getMipmaps(image.format, k_side, k_side);
        image.mipmaps.resize(1);

        for(uint32_t i = 0; i < k_side * k_side; ++i)
        {
            for(const uint32_t value : {100 + i, 60 + i * 4, 230u, 255u})
                image.bytes.push_back(static_cast<std::byte>(value));
        }

        const TextureData plain = TextureCompressor({.kind = TextureKind::Normal, .compressed = false}).convert(image);
        const TextureData flipped = TextureCompressor({.kind = TextureKind::Normal, .compressed = false, .flipGreen = true}).convert(image);
        REQUIRE(plain.mipmaps.size() == 3);
        REQUIRE(flipped.bytes.size() == plain.bytes.size());

        for(size_t i = 0; i < plain.bytes.size(); ++i)
        {
            const int before = static_cast<int>(plain.bytes[i]);
            const int after = static_cast<int>(flipped.bytes[i]);
            const bool isGreen = i % sizeof(Pixel) == 1;

            CHECK(after == doctest::Approx(isGreen ? 255 - before : before).epsilon(0.02));
        }

        CHECK(static_cast<int>(flipped.bytes[1]) == 195);

        const TextureData small = TextureCompressor({.kind = TextureKind::Normal, .flipGreen = true}).convert(image);
        CHECK(small.format == gpu::Format::BC5Unorm);
        CHECK(small.bytes != TextureCompressor({.kind = TextureKind::Normal}).convert(image).bytes);
    }

    TEST_CASE("Textures: the flipped and the plain copy are kept side by side")
    {
        const TestFolder folder;
        const std::filesystem::path assets = folder.getPath() / "assets";
        const std::filesystem::path bumps = writeTga(assets / "bumps.tga", 1, {{128, 28, 200, 255}});

        const TextureCache cache(folder.getPath() / "cache", assets);
        TextureData image;
        REQUIRE(loadTexture(bumps, image));

        for(const bool flipGreen : {false, true})
        {
            const TextureImport settings{.kind = TextureKind::Normal, .compressed = false, .flipGreen = flipGreen};
            const std::optional<TextureCacheKey> key = cache.makeKey({bumps, std::nullopt}, settings);
            REQUIRE(key);
            REQUIRE(cache.save(*key, TextureCompressor(settings).convert(image)));
        }

        for(const bool flipGreen : {false, true})
        {
            const TextureImport settings{.kind = TextureKind::Normal, .compressed = false, .flipGreen = flipGreen};
            TextureData loaded;
            REQUIRE(cache.load(*cache.makeKey({bumps, std::nullopt}, settings), loaded));
            CHECK(static_cast<int>(loaded.bytes.at(1)) == (flipGreen ? 227 : 28));
        }

        CHECK(cache.removeOutdated() == 0);
        std::filesystem::remove(bumps);
        CHECK(cache.removeOutdated() == 2);
    }

    TEST_CASE("Textures: a maximum size uses the smaller mipmaps of the full copy")
    {
        constexpr uint8_t k_width = 64;
        constexpr size_t k_pixels = 64 * 32;

        std::vector<Pixel> pixels(k_pixels);

        for(size_t i = 0; i < k_pixels; ++i)
            pixels[i] = {static_cast<uint8_t>(i * 7), static_cast<uint8_t>(i / k_width * 8), static_cast<uint8_t>(i % k_width * 4), 255};

        for(const bool startsLimited : {false, true})
        {
            CAPTURE(startsLimited);
            const TestFolder folder;
            const std::filesystem::path assets = folder.getPath() / "assets";
            const std::filesystem::path tiles = writeTga(assets / "tiles.tga", k_width, pixels);
            const TextureCache cache(folder.getPath() / "cache", assets);

            const auto load = [&](uint32_t maximumSize)
            {
                std::optional<ImportedTexture> imported = ImportedTexture::load(cache, {tiles, std::nullopt}, {.kind = TextureKind::Color, .maximumSize = maximumSize}, true);
                REQUIRE(imported);
                return *std::move(imported);
            };

            const ImportedTexture first = load(startsLimited ? 16 : k_fullSize);
            CHECK_FALSE(first.cached);
            CHECK(first.data.width == (startsLimited ? 16 : 64));

            const ImportedTexture full = load(k_fullSize);
            CHECK(full.cached);
            CHECK(full.data.width == 64);
            CHECK(full.data.height == 32);
            CHECK(full.data.mipmaps.size() == 7);

            for(const uint32_t maximumSize : {16u, 20u, 31u})
            {
                const ImportedTexture small = load(maximumSize);
                CHECK(small.cached);
                CHECK(small.data.format == full.data.format);
                CHECK(small.data.width == 16);
                CHECK(small.data.height == 8);
                REQUIRE(small.data.mipmaps.size() == 5);
                CHECK(small.data.mipmaps.front().offset == 0);
                CHECK(small.data.mipmaps.back().offset + small.data.mipmaps.back().size == small.data.bytes.size());
                CHECK(small.data.bytes == std::vector(full.data.bytes.end() - static_cast<std::ptrdiff_t>(small.data.bytes.size()), full.data.bytes.end()));

                if(startsLimited && maximumSize == 16)
                    CHECK(small.data.bytes == first.data.bytes);
            }

            CHECK(makeLookChecksum(load(32).data) == makeLookChecksum(full.data));
            CHECK(load(64).data.bytes == full.data.bytes);
            CHECK(load(4096).data.bytes == full.data.bytes);
            CHECK(load(1).data.width == 1);
        }
    }

    TEST_CASE("Textures: a maximum size works for DDS files with mipmaps")
    {
        constexpr uint8_t k_tilt = 100;
        constexpr uint64_t k_blockBytes = 16;

        const TestFolder folder;
        const TextureCache cache(folder.getPath() / "cache", folder.getPath());
        const std::filesystem::path several = writeFlatNormal(folder.getPath() / "several.dds", k_tilt, 64, 3);
        const std::filesystem::path single = writeFlatNormal(folder.getPath() / "single.dds", k_tilt, 64);

        const auto check = [&cache](const std::filesystem::path& file, uint32_t maximumSize, uint32_t side, size_t levels, uint8_t firstByte)
        {
            CAPTURE(maximumSize);
            const std::optional<ImportedTexture> imported = ImportedTexture::load(cache, {file, std::nullopt}, {.kind = TextureKind::Normal, .maximumSize = maximumSize}, true);
            REQUIRE(imported);

            const TextureData& data = imported->data;
            CHECK(data.format == gpu::Format::BC5Unorm);
            CHECK(data.width == side);
            CHECK(data.height == side);
            REQUIRE(data.mipmaps.size() == levels);
            CHECK(data.mipmaps.front().offset == 0);
            CHECK(data.mipmaps.front().size == uint64_t{side} * side);
            CHECK(data.mipmaps.back().offset + data.mipmaps.back().size == data.bytes.size());
            CHECK(static_cast<uint8_t>(data.bytes.front()) == firstByte);
        };

        check(several, k_fullSize, 64, 3, k_tilt);
        check(several, 64, 64, 3, k_tilt);
        check(several, 32, 32, 2, k_tilt + 1);
        check(several, 16, 16, 1, k_tilt + 2);
        check(several, 4, 16, 1, k_tilt + 2);
        check(single, 16, 64, 1, k_tilt);
        CHECK_FALSE(std::filesystem::exists(folder.getPath() / "cache"));

        TextureData layout;
        REQUIRE(loadTextureLayout(several, layout));
        CHECK(layout.width == 64);
        CHECK(layout.mipmaps.size() == 3);
        CHECK(layout.mipmaps.back().size == 16 * k_blockBytes);
        CHECK(layout.bytes.empty());
    }

    TEST_CASE("Textures: the size of a picture is known without reading it")
    {
        const TestFolder folder;

        TextureData layout;
        REQUIRE(loadTextureLayout(writeTga(folder.getPath() / "wide.tga", 4, std::vector<Pixel>(8, {50, 50, 50, 255})), layout));
        CHECK(layout.width == 4);
        CHECK(layout.height == 2);
        CHECK(layout.bytes.empty());

        CHECK_FALSE(loadTextureLayout(folder.write("broken.png", "no picture"), layout));
        CHECK_FALSE(loadTextureLayout(folder.write("broken.dds", "no picture"), layout));
        CHECK_FALSE(loadTextureLayout(folder.getPath() / "missing.dds", layout));
        CHECK(layout.width == 4);
    }

    TEST_CASE("Textures: a combined texture is as big as its files may be")
    {
        const TestFolder folder;
        const std::filesystem::path assets = folder.getPath() / "assets";
        const std::filesystem::path rough = writeTga(assets / "rough.tga", 64, std::vector<Pixel>(64, {50, 50, 50, 255}));
        const std::filesystem::path metal = writeTga(assets / "metal.tga", 16, std::vector<Pixel>(16, {50, 50, 50, 255}));
        const std::filesystem::path odd = writeTga(assets / "odd.tga", 5, std::vector<Pixel>(5, {50, 50, 50, 255}));
        const std::filesystem::path lost = assets / "lost.tga";

        AssetDatabase database;
        REQUIRE(database.scan(assets));

        const auto find = [&database](const Channels& channels) { return TextureSource{{}, channels}.findMaximumSize(database); };
        CHECK(find({k_none, rough, metal}) == k_fullSize);

        REQUIRE(database.setTextureSettings(rough, {.maximumSize = 32}));
        CHECK(find({k_none, rough, metal}) == 32);
        CHECK(find({k_none, metal, metal}) == k_fullSize);
        CHECK(TextureSource{rough, {}}.findMaximumSize(database) == 32);
        CHECK(TextureSource{metal, {}}.findMaximumSize(database) == k_fullSize);

        REQUIRE(database.setTextureSettings(rough, {.maximumSize = 4}));
        CHECK(find({k_none, rough, metal}) == 16);
        CHECK(find({odd, rough, k_none}) == 8);
        CHECK(find({lost, rough, rough}) == 4);

        REQUIRE(database.setTextureSettings(metal, {.maximumSize = 1024}));
        CHECK(find({k_none, rough, metal}) == 16);

        REQUIRE(database.setTextureSettings(rough, {}));
        REQUIRE(database.setTextureSettings(metal, {.maximumSize = 8}));
        CHECK(find({k_none, rough, metal}) == 64);
    }

    TEST_CASE("Textures: a combined texture stops only at the edges where all of its files stop")
    {
        using gpu::TextureTiling;

        const TestFolder folder;
        const std::filesystem::path assets = folder.getPath() / "assets";
        const std::filesystem::path rough = writeTga(assets / "rough.tga", 4, std::vector<Pixel>(16, {50, 50, 50, 255}));
        const std::filesystem::path metal = writeTga(assets / "metal.tga", 4, std::vector<Pixel>(16, {50, 50, 50, 255}));

        AssetDatabase database;
        REQUIRE(database.scan(assets));

        const auto find = [&](TextureTiling roughTiling, TextureTiling metalTiling)
        {
            REQUIRE(database.setTextureSettings(rough, {.tiling = roughTiling}));
            REQUIRE(database.setTextureSettings(metal, {.tiling = metalTiling}));
            return TextureSource{{}, Channels{k_none, rough, metal}}.findTiling(database);
        };

        CHECK(find(TextureTiling::Repeat, TextureTiling::Repeat) == TextureTiling::Repeat);
        CHECK(find(TextureTiling::Off, TextureTiling::Repeat) == TextureTiling::Repeat);
        CHECK(find(TextureTiling::OnlySideways, TextureTiling::OnlyUpDown) == TextureTiling::Repeat);
        CHECK(find(TextureTiling::OnlySideways, TextureTiling::Off) == TextureTiling::OnlySideways);
        CHECK(find(TextureTiling::Off, TextureTiling::OnlyUpDown) == TextureTiling::OnlyUpDown);
        CHECK(find(TextureTiling::OnlyUpDown, TextureTiling::Off) == TextureTiling::OnlyUpDown);
        CHECK(find(TextureTiling::Off, TextureTiling::Off) == TextureTiling::Off);

        REQUIRE(database.setTextureSettings(rough, {.tiling = TextureTiling::OnlyUpDown}));
        CHECK(TextureSource{rough, {}}.findTiling(database) == TextureTiling::OnlyUpDown);
        CHECK(TextureSource{assets / "lost.tga", {}}.findTiling(database) == TextureTiling::Repeat);
    }

    TEST_CASE("Textures: a combined texture always has its full size when one of its files says so")
    {
        const TestFolder folder;
        const std::filesystem::path assets = folder.getPath() / "assets";
        const std::filesystem::path rough = writeTga(assets / "rough.tga", 4, std::vector<Pixel>(16, {50, 50, 50, 255}));
        const std::filesystem::path metal = writeTga(assets / "metal.tga", 4, std::vector<Pixel>(16, {50, 50, 50, 255}));

        AssetDatabase database;
        REQUIRE(database.scan(assets));

        const TextureSource both{{}, Channels{k_none, rough, metal}};
        CHECK_FALSE(both.isAlwaysFullSize(database));

        REQUIRE(database.setTextureSettings(metal, {.alwaysFullSize = true}));
        CHECK(both.isAlwaysFullSize(database));
        CHECK(TextureSource{metal, {}}.isAlwaysFullSize(database));
        CHECK_FALSE(TextureSource{rough, {}}.isAlwaysFullSize(database));
        CHECK_FALSE(TextureSource{assets / "lost.tga", {}}.isAlwaysFullSize(database));
    }

    TEST_CASE("Textures: the shader number says which texture and how it repeats")
    {
        using gpu::TextureTiling;

        constexpr uint32_t k_texture = 1234;
        CHECK(gpu::addTiling(k_texture, TextureTiling::Repeat) == k_texture);

        std::vector<uint32_t> numbers;

        for(const TextureTiling tiling : {TextureTiling::Repeat, TextureTiling::OnlySideways, TextureTiling::OnlyUpDown, TextureTiling::Off})
        {
            CAPTURE(static_cast<int>(tiling));
            const uint32_t number = gpu::addTiling(gpu::addMissingLevels(k_texture, 3), tiling);
            CHECK((number & 0x00FFFFFFu) == k_texture);
            CHECK(((number >> 24) & 15u) == 3);
            CHECK((number >> 28) == gpu::getSamplerIndex(tiling));
            CHECK(std::ranges::find(numbers, number) == numbers.end());
            CHECK(gpu::makeTiling(gpu::repeatsSideways(tiling), gpu::repeatsUpDown(tiling)) == tiling);
            numbers.push_back(number);
        }

        CHECK(gpu::addMissingLevels(k_texture, 0) == k_texture);
        CHECK((gpu::addMissingLevels(k_texture, 99) & 0x00FFFFFFu) == k_texture);

        CHECK(gpu::repeatsSideways(TextureTiling::OnlySideways));
        CHECK_FALSE(gpu::repeatsUpDown(TextureTiling::OnlySideways));
        CHECK(gpu::repeatsUpDown(TextureTiling::OnlyUpDown));
        CHECK_FALSE(gpu::repeatsSideways(TextureTiling::OnlyUpDown));
    }

    TEST_CASE("Textures: a normal texture is recognised by its pixels")
    {
        const TestFolder folder;
        const auto guess = [&folder](const std::vector<Pixel>& pixels) { return TextureImporter::guessKind(writeTga(folder.getPath() / "guess.tga", 2, pixels)); };

        CHECK(guess(std::vector<Pixel>(4, {128, 128, 255, 255})) == TextureKind::Normal);
        CHECK(guess({{218, 128, 218, 255}, {38, 128, 218, 255}, {128, 218, 218, 255}, {128, 38, 218, 255}}) == TextureKind::Normal);
        CHECK(guess({{200, 40, 40, 255}, {128, 128, 128, 255}, {255, 255, 255, 255}, {0, 0, 0, 255}}) == TextureKind::Color);
        CHECK(guess(std::vector<Pixel>(4, {218, 128, 218, 255})) == TextureKind::Color);

        CHECK(TextureImporter::guessKind(writeFlatNormal(folder.getPath() / "flat.dds")) == TextureKind::Normal);
        CHECK(TextureImporter::guessKind(writeFlatNormal(folder.getPath() / "tilted.dds", 200)) == TextureKind::Normal);
        CHECK(TextureImporter::guessKind(folder.write("broken.png", "no picture")) == TextureKind::Color);
        CHECK(TextureImporter::guessKind(folder.getPath() / "missing.png") == TextureKind::Color);
    }
} //namespace vlx::tests

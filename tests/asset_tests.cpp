#include "test_folder.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/assets/asset_meta.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

namespace vlx::tests
{
    using engine::assets::AssetDatabase;
    using engine::assets::AssetId;
    using engine::assets::AssetMeta;
    using engine::assets::AssetReference;
    using engine::assets::TextureSettings;

    static std::vector<std::filesystem::path> getTextures(const AssetDatabase& database)
    {
        std::vector<std::filesystem::path> textures;
        database.eachTexture([&textures](const std::filesystem::path& texture) { textures.push_back(texture); });
        std::ranges::sort(textures);
        return textures;
    }

    TEST_CASE("Assets: textures are found without getting a .vlxmeta")
    {
        const TestFolder folder;
        const std::filesystem::path metal = folder.write("assets/maps/metal.DDS", "metal");
        const std::filesystem::path wood = folder.write("assets/wood.png", "wood");
        folder.write("assets/notes.txt", "notes");

        AssetDatabase database;
        REQUIRE(database.scan(folder.getPath() / "assets"));

        CHECK(getTextures(database) == std::vector{metal, wood});
        CHECK(database.getCount() == 0);
        CHECK_FALSE(database.getTextureSettings(wood).compressed.has_value());
        CHECK_FALSE(database.findTexture(folder.getPath() / "assets/notes.txt"));

        for(const std::filesystem::path& texture : {metal, wood})
            CHECK_FALSE(std::filesystem::exists(engine::assets::getMetaPath(texture)));
    }

    TEST_CASE("Assets: a texture keeps its ID and its settings when it moves")
    {
        const TestFolder folder;
        const std::filesystem::path assets = folder.getPath() / "assets";
        const std::filesystem::path wood = folder.write("assets/wood.png", "wood");
        const std::filesystem::path moved = assets / "maps/oak.png";

        AssetDatabase database;
        REQUIRE(database.scan(assets));

        const std::optional<AssetId> id = database.getOrCreateTextureId(wood);
        REQUIRE(id);
        CHECK(database.findId(wood) == id);

        for(const TextureSettings& settings : {TextureSettings{true}, TextureSettings{std::nullopt, true}, TextureSettings{}, TextureSettings{false, true}})
        {
            REQUIRE(database.setTextureSettings(wood, settings));
            CHECK(database.getOrCreateTextureId(wood) == id);
            CHECK((database.getTextureSettings(wood) == settings));

            AssetDatabase reopened;
            REQUIRE(reopened.scan(assets));
            CHECK(reopened.findId(wood) == id);
            CHECK((reopened.getTextureSettings(wood) == settings));
        }

        std::filesystem::create_directories(moved.parent_path());
        std::filesystem::rename(wood, moved);
        std::filesystem::rename(engine::assets::getMetaPath(wood), engine::assets::getMetaPath(moved));

        REQUIRE(database.scan(assets));
        CHECK(database.findPath(*id) == moved);
        CHECK((database.getTextureSettings(moved) == TextureSettings{false, true}));
        CHECK_FALSE(database.findTexture(wood));
    }

    TEST_CASE("Assets: a texture is found when upper and lower case differ")
    {
        const TestFolder folder;
        const std::filesystem::path floor = folder.write("assets/floor_Color.png", "floor");
        const std::filesystem::path asked = folder.getPath() / "assets/maps/../FLOOR_color.PNG";

        AssetDatabase database;
        REQUIRE(database.scan(folder.getPath() / "assets"));
        CHECK(database.findTexture(asked) == floor);

        REQUIRE(database.setTextureSettings(asked, {false}));
        CHECK(database.getTextureSettings(floor).compressed == false);
        CHECK(database.getOrCreateTextureId(asked) == database.findId(floor));
        CHECK(std::filesystem::exists(engine::assets::getMetaPath(floor)));
    }

    TEST_CASE("Assets: a copied texture gets its own ID and keeps its settings")
    {
        const TestFolder folder;
        const std::filesystem::path assets = folder.getPath() / "assets";
        const std::filesystem::path wood = folder.write("assets/wood.png", "wood");
        const std::filesystem::path copy = assets / "wood copy.png";

        AssetDatabase database;
        REQUIRE(database.scan(assets));
        REQUIRE(database.setTextureSettings(wood, {false}));
        const std::optional<AssetId> id = database.findId(wood);

        std::filesystem::copy_file(wood, copy);
        std::filesystem::copy_file(engine::assets::getMetaPath(wood), engine::assets::getMetaPath(copy));
        REQUIRE(database.scan(assets));

        CHECK(database.findId(wood) == id);
        REQUIRE(database.findId(copy));
        CHECK(database.findId(copy) != id);
        CHECK(database.getTextureSettings(wood).compressed == false);
        CHECK(database.getTextureSettings(copy).compressed == false);
    }

    TEST_CASE("Assets: a broken .vlxmeta of a texture is never replaced")
    {
        const TestFolder folder;
        const std::filesystem::path wood = folder.write("assets/wood.png", "wood");
        const std::filesystem::path meta = folder.write("assets/wood.png.vlxmeta", "broken");

        AssetDatabase database;
        REQUIRE(database.scan(folder.getPath() / "assets"));
        CHECK(getTextures(database) == std::vector{wood});
        CHECK_FALSE(database.getOrCreateTextureId(wood));
        CHECK_FALSE(database.setTextureSettings(wood, {false}));
        CHECK_FALSE(database.getTextureSettings(wood).compressed.has_value());
        CHECK(std::filesystem::file_size(meta) == 6);
    }

    TEST_CASE("Assets: the maximum size of a texture is only written when there is one")
    {
        const TestFolder folder;
        const std::filesystem::path wood = folder.write("assets/wood.png", "wood");
        const std::filesystem::path meta = engine::assets::getMetaPath(wood);

        AssetDatabase database;
        REQUIRE(database.scan(folder.getPath() / "assets"));

        const auto writesSize = [&meta]
        {
            std::ifstream file(meta);
            return std::string(std::istreambuf_iterator<char>(file), {}).find("maximumSize") != std::string::npos;
        };

        REQUIRE(database.setTextureSettings(wood, {.flipGreen = true, .maximumSize = 512}));
        CHECK(writesSize());

        AssetMeta loaded;
        REQUIRE(engine::assets::loadAssetMeta(meta, loaded));
        CHECK(loaded.textureSettings.maximumSize == 512);
        CHECK(loaded.textureSettings.flipGreen);

        REQUIRE(database.setTextureSettings(wood, {.flipGreen = true}));
        CHECK_FALSE(writesSize());
        REQUIRE(engine::assets::loadAssetMeta(meta, loaded));
        CHECK(loaded.textureSettings.maximumSize == engine::assets::k_fullSize);

        folder.write("assets/wood.png.vlxmeta", R"({"formatVersion": 1, "id": "0000000000000001", "maximumSize": 0})");
        REQUIRE(engine::assets::loadAssetMeta(meta, loaded));
        CHECK(loaded.textureSettings.maximumSize == 1);
    }

    TEST_CASE("Assets: the tiling of a texture comes back and is only written when it is not the ordinary one")
    {
        using gpu::TextureTiling;

        const TestFolder folder;
        const std::filesystem::path wood = folder.write("assets/wood.png", "wood");
        const std::filesystem::path meta = engine::assets::getMetaPath(wood);

        AssetDatabase database;
        REQUIRE(database.scan(folder.getPath() / "assets"));

        const auto writesTiling = [&meta]
        {
            std::ifstream file(meta);
            return std::string(std::istreambuf_iterator<char>(file), {}).find("tiling") != std::string::npos;
        };

        for(const TextureTiling tiling : {TextureTiling::OnlySideways, TextureTiling::OnlyUpDown, TextureTiling::Off, TextureTiling::Repeat})
        {
            CAPTURE(static_cast<int>(tiling));
            REQUIRE(database.setTextureSettings(wood, {.maximumSize = 512, .tiling = tiling}));
            CHECK(writesTiling() == (tiling != TextureTiling::Repeat));

            AssetMeta loaded;
            REQUIRE(engine::assets::loadAssetMeta(meta, loaded));
            CHECK(loaded.textureSettings == TextureSettings{.maximumSize = 512, .tiling = tiling});
        }

        AssetMeta loaded;
        folder.write("assets/wood.png.vlxmeta", R"({"formatVersion": 1, "id": "0000000000000001", "flipGreen": true, "tiling": "diagonal"})");
        REQUIRE(engine::assets::loadAssetMeta(meta, loaded));
        CHECK(loaded.textureSettings == TextureSettings{.flipGreen = true});
    }

    TEST_CASE("Assets: a texture that always has its full size comes back and is only written when it is set")
    {
        const TestFolder folder;
        const std::filesystem::path sign = folder.write("assets/sign.png", "sign");
        const std::filesystem::path meta = engine::assets::getMetaPath(sign);

        AssetDatabase database;
        REQUIRE(database.scan(folder.getPath() / "assets"));

        for(const bool alwaysFullSize : {true, false})
        {
            CAPTURE(alwaysFullSize);
            REQUIRE(database.setTextureSettings(sign, {.maximumSize = 512, .alwaysFullSize = alwaysFullSize}));

            std::ifstream file(meta);
            const std::string text(std::istreambuf_iterator<char>(file), {});
            CHECK((text.find("alwaysFullSize") != std::string::npos) == alwaysFullSize);

            AssetMeta loaded;
            REQUIRE(engine::assets::loadAssetMeta(meta, loaded));
            CHECK(loaded.textureSettings == TextureSettings{.maximumSize = 512, .alwaysFullSize = alwaysFullSize});
        }
    }

    TEST_CASE("Assets: a texture outside of the project gets no ID")
    {
        const TestFolder folder;
        const std::filesystem::path outside = folder.write("downloads/wood.png", "wood");
        folder.write("assets/notes.txt", "notes");

        AssetDatabase database;
        REQUIRE(database.scan(folder.getPath() / "assets"));
        CHECK_FALSE(database.getOrCreateTextureId(outside));
        CHECK_FALSE(database.setTextureSettings(outside, {false}));
        CHECK_FALSE(std::filesystem::exists(engine::assets::getMetaPath(outside)));
    }

    TEST_CASE("Assets: pointing at a texture gives it an ID when that is possible")
    {
        const TestFolder folder;
        const std::filesystem::path wood = folder.write("assets/maps/wood.png", "wood");
        const std::filesystem::path broken = folder.write("assets/broken.png", "broken");
        folder.write("assets/broken.png.vlxmeta", "broken");

        AssetDatabase database;
        REQUIRE(database.scan(folder.getPath() / "assets"));

        const AssetReference first = database.makeTextureReference(wood);
        CHECK(first.asset.isValid());
        CHECK(first.lastPath == "maps/wood.png");
        CHECK(database.makeTextureReference(wood) == first);
        CHECK(database.findId(wood) == first.asset);
        CHECK(database.findPath(first) == wood);

        const AssetReference second = database.makeTextureReference(broken);
        CHECK_FALSE(second.asset.isValid());
        CHECK(database.findPath(second) == broken);
    }
} //namespace vlx::tests

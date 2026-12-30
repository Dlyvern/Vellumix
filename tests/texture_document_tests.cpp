#include "test_folder.hpp"
#include "test_textures.hpp"

#include "texture_document.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/texture_data.hpp"
#include "engine/assets/texture_import.hpp"

#include "vellumix/core/thread_pool.hpp"

#include <doctest/doctest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <optional>
#include <thread>
#include <vector>

namespace vlx::tests
{
    using editor::TextureDocument;
    using engine::assets::AssetDatabase;
    using engine::assets::TextureData;
    using engine::assets::TextureImport;
    using engine::assets::TextureKind;

    class TextureProject
    {
    public:
        TextureProject()
        {
            writeTga(assets / "bumps.tga", 4, std::vector<TestPixel>(16, {128, 98, 251, 255}));
            writeTga(assets / "wood.tga", 4, std::vector<TestPixel>(16, {120, 60, 20, 255}));
            writeTga(assets / "tiles.tga", 128, std::vector<TestPixel>(128 * 64, {120, 60, 20, 255}));
            writeFlatNormal(assets / "flat.dds");
            writeFlatNormal(assets / "several.dds", 128, 128, 3);
            folder.write("assets/broken.png", "no picture");

            REQUIRE(database.scan(assets));
            document.onChanged = [this](const std::filesystem::path& texture) { changed.push_back(texture); };
        }

        bool finishReading()
        {
            constexpr std::chrono::seconds k_patience{20};
            const auto end = std::chrono::steady_clock::now() + k_patience;

            while(std::chrono::steady_clock::now() < end)
            {
                if(document.update())
                    return true;

                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }

            return false;
        }

        std::optional<TextureData> open(const std::filesystem::path& name)
        {
            document.open(assets / name);
            REQUIRE(document.isLoading());
            REQUIRE(finishReading());
            return document.takeData();
        }

        std::ptrdiff_t countCachedTextures() const
        {
            return std::distance(std::filesystem::directory_iterator(database.getCacheDirectory() / "textures"), std::filesystem::directory_iterator());
        }

        const TestFolder folder;
        const std::filesystem::path assets{folder.getPath() / "assets"};
        AssetDatabase database;
        core::ThreadPool threadPool{1};
        std::optional<TextureImport> use;
        std::vector<std::filesystem::path> changed;
        TextureDocument document{database, threadPool, [this](const std::filesystem::path&) { return use; }};
    };

    TEST_CASE("Texture window: a texture tells what it is and what it needs")
    {
        TextureProject project;
        const TextureDocument& document = project.document;

        const std::optional<TextureData> data = project.open("wood.tga");
        REQUIRE(data);
        CHECK(data->format == gpu::Format::BC7Unorm);
        CHECK(document.getName() == "wood.tga");
        CHECK(document.getInfo().width == 4);
        CHECK(document.getInfo().height == 4);
        CHECK(document.getInfo().levels == 3);
        CHECK(document.getInfo().memoryBytes == data->bytes.size());
        CHECK(document.getInfo().fileBytes == std::filesystem::file_size(project.assets / "wood.tga"));
        CHECK(document.getMemoryBytes(true) == data->bytes.size());
        CHECK(document.getMemoryBytes(false) == (16 + 4 + 1) * 4);

        CHECK_FALSE(document.isUsed());
        CHECK(document.getKind() == TextureKind::Color);
        CHECK(document.canCompress());
        CHECK(document.isCompressed());
        CHECK_FALSE(document.canFlipGreen());

        CHECK_FALSE(project.document.takeData());
        CHECK_FALSE(project.document.update());
        project.document.refresh();
        CHECK_FALSE(document.isLoading());
        CHECK_FALSE(std::filesystem::exists(engine::assets::getMetaPath(project.assets / "wood.tga")));
    }

    TEST_CASE("Texture window: the materials decide what a texture is used for")
    {
        TextureProject project;
        project.use = TextureImport{.kind = TextureKind::Data, .compressed = false};

        const std::optional<TextureData> data = project.open("bumps.tga");
        REQUIRE(data);
        CHECK(data->format == gpu::Format::RGBA8Unorm);
        CHECK(project.document.isUsed());
        CHECK(project.document.getKind() == TextureKind::Data);
        CHECK_FALSE(project.document.isCompressed());
        CHECK_FALSE(project.document.canFlipGreen());

        project.document.refresh();
        CHECK_FALSE(project.document.isLoading());

        project.use->kind = TextureKind::Normal;
        project.document.refresh();
        REQUIRE(project.document.isLoading());
        REQUIRE(project.finishReading());
        CHECK(project.document.canFlipGreen());

        project.use.reset();
        project.document.refresh();
        CHECK_FALSE(project.document.isLoading());
        CHECK_FALSE(project.document.isUsed());
        CHECK(project.document.getKind() == TextureKind::Normal);
    }

    TEST_CASE("Texture window: settings work right away and can be undone")
    {
        TextureProject project;
        TextureDocument& document = project.document;
        const std::filesystem::path bumps = project.assets / "bumps.tga";

        REQUIRE(project.open("bumps.tga"));
        REQUIRE(document.canFlipGreen());

        document.setCompressed(true);
        document.setGreenFlipped(false);
        CHECK(project.changed.empty());
        CHECK_FALSE(document.isLoading());

        document.setCompressed(false);
        document.endFrame(false);
        CHECK(project.changed == std::vector{bumps});
        CHECK(project.database.getTextureSettings(bumps).compressed == false);
        REQUIRE(project.finishReading());

        const std::optional<TextureData> plain = document.takeData();
        REQUIRE(plain);
        CHECK(plain->format == gpu::Format::RGBA8Unorm);
        CHECK(static_cast<int>(plain->bytes.at(1)) == 98);

        document.setGreenFlipped(true);
        document.endFrame(false);
        CHECK(project.changed.size() == 2);
        REQUIRE(project.finishReading());

        const std::optional<TextureData> flipped = document.takeData();
        REQUIRE(flipped);
        CHECK(static_cast<int>(flipped->bytes.at(1)) == 157);

        AssetDatabase reopened;
        REQUIRE(reopened.scan(project.assets));
        CHECK(reopened.getTextureSettings(bumps).flipGreen);
        CHECK(reopened.getTextureSettings(bumps).compressed == false);

        CHECK(project.countCachedTextures() == 3);

        document.getHistory().undo();
        CHECK_FALSE(document.isGreenFlipped());
        CHECK_FALSE(document.isCompressed());
        CHECK_FALSE(project.database.getTextureSettings(bumps).flipGreen);

        document.getHistory().undo();
        CHECK(document.isCompressed());
        CHECK_FALSE(project.database.getTextureSettings(bumps).compressed.has_value());
        CHECK(project.changed.size() == 4);

        REQUIRE(project.finishReading());
        CHECK(document.getInfo().format == gpu::Format::BC5Unorm);

        document.getHistory().redo();
        document.getHistory().redo();
        CHECK(document.isGreenFlipped());
        CHECK_FALSE(document.isCompressed());

        CHECK(project.changed.size() == 6);

        REQUIRE(project.open("wood.tga"));
        document.getHistory().undo();
        CHECK_FALSE(document.isGreenFlipped());
        CHECK(project.changed.size() == 6);
        CHECK(project.database.getTextureSettings(bumps).flipGreen);
    }

    static std::vector<uint32_t> getSides(const TextureDocument& document)
    {
        std::vector<uint32_t> sides;

        for(const editor::TextureSize& size : document.getSizes())
            sides.push_back(size.side);

        return sides;
    }

    TEST_CASE("Texture window: a maximum size works right away and can be undone")
    {
        constexpr uint32_t k_fullSize = engine::assets::k_fullSize;

        TextureProject project;
        TextureDocument& document = project.document;
        const std::filesystem::path tiles = project.assets / "tiles.tga";

        const std::optional<TextureData> full = project.open("tiles.tga");
        REQUIRE(full);
        REQUIRE(getSides(document) == std::vector<uint32_t>{128, 64, 32});
        CHECK(document.canChooseSize());
        CHECK(document.getChosenSize() == 0);
        CHECK(document.getSizes()[0].memoryBytes == full->bytes.size());

        document.chooseSize(0);
        document.chooseSize(3);
        CHECK(project.changed.empty());
        CHECK_FALSE(document.isLoading());

        document.chooseSize(1);
        document.endFrame(false);
        CHECK(project.changed == std::vector{tiles});
        CHECK(document.getChosenSize() == 1);
        CHECK(project.database.getTextureSettings(tiles).maximumSize == 64);
        REQUIRE(project.finishReading());

        const std::optional<TextureData> small = document.takeData();
        REQUIRE(small);
        CHECK(small->bytes.size() == document.getSizes()[1].memoryBytes);
        CHECK(document.getMemoryBytes(true) == small->bytes.size());
        CHECK(document.getMemoryBytes(false) == (64 * 32 + 32 * 16 + 16 * 8 + 8 * 4 + 4 * 2 + 2 + 1) * 4);
        CHECK(document.getInfo().width == 64);
        CHECK(document.getInfo().height == 32);
        CHECK(document.getInfo().levels == 7);
        CHECK(document.getInfo().fileWidth == 128);
        CHECK(document.getInfo().fileHeight == 64);
        CHECK(getSides(document) == std::vector<uint32_t>{128, 64, 32});
        CHECK(project.countCachedTextures() == 1);

        AssetDatabase reopened;
        REQUIRE(reopened.scan(project.assets));
        CHECK(reopened.getTextureSettings(tiles).maximumSize == 64);

        document.setCompressed(false);
        document.endFrame(false);
        REQUIRE(project.finishReading());
        CHECK(document.getInfo().width == 64);
        CHECK(document.getInfo().memoryBytes == document.getSizes()[1].memoryBytes);

        document.chooseSize(0);
        document.endFrame(false);
        CHECK(project.database.getTextureSettings(tiles).maximumSize == k_fullSize);
        CHECK_FALSE(document.isCompressed());
        REQUIRE(project.finishReading());
        CHECK(document.getInfo().width == 128);

        document.getHistory().undo();
        CHECK(document.getChosenSize() == 1);
        document.getHistory().undo();
        document.getHistory().undo();
        CHECK(document.getChosenSize() == 0);
        CHECK(project.database.getTextureSettings(tiles) == engine::assets::TextureSettings{});

        document.getHistory().redo();
        CHECK(project.database.getTextureSettings(tiles).maximumSize == 64);
        REQUIRE(project.finishReading());
        CHECK(document.getInfo().width == 64);
    }

    TEST_CASE("Texture window: a maximum size that does not fit the texture still shows what is used")
    {
        TextureProject project;
        const TextureDocument& document = project.document;

        struct Expected
        {
            uint32_t maximumSize;
            size_t chosen;
            uint32_t width;
        };

        for(const Expected& expected : {Expected{4096, 0, 128}, Expected{100, 1, 64}, Expected{8, 2, 8}})
        {
            CAPTURE(expected.maximumSize);
            REQUIRE(project.database.setTextureSettings(project.assets / "tiles.tga", {.maximumSize = expected.maximumSize}));
            REQUIRE(project.open("tiles.tga"));
            CHECK(document.getChosenSize() == expected.chosen);
            CHECK(document.getInfo().width == expected.width);
        }

        project.use = TextureImport{.kind = TextureKind::Color, .maximumSize = 16};
        REQUIRE(project.open("wood.tga"));
        CHECK_FALSE(document.canChooseSize());

        REQUIRE(project.database.setTextureSettings(project.assets / "tiles.tga", {}));
        REQUIRE(project.open("tiles.tga"));
        CHECK(document.getChosenSize() == 0);
        CHECK(document.getInfo().width == 128);
    }

    TEST_CASE("Texture window: a DDS file with mipmaps can be made smaller")
    {
        TextureProject project;
        TextureDocument& document = project.document;

        REQUIRE(project.open("several.dds"));
        REQUIRE(getSides(document) == std::vector<uint32_t>{128, 64, 32});
        CHECK(document.getSizes()[0].memoryBytes == 128 * 128 + 64 * 64 + 32 * 32);
        CHECK(document.getSizes()[2].memoryBytes == 32 * 32);

        document.chooseSize(2);
        REQUIRE(project.finishReading());
        CHECK(document.getInfo().width == 32);
        CHECK(document.getInfo().levels == 1);
        CHECK(document.getInfo().memoryBytes == 32 * 32);
        CHECK(document.getInfo().fileWidth == 128);
        CHECK(getSides(document) == std::vector<uint32_t>{128, 64, 32});

        REQUIRE(project.open("flat.dds"));
        CHECK_FALSE(document.canChooseSize());
        document.chooseSize(1);
        CHECK_FALSE(document.isLoading());
    }

    TEST_CASE("Texture window: the tiling works for every texture without reading it again")
    {
        using gpu::TextureTiling;

        TextureProject project;
        TextureDocument& document = project.document;

        for(const char* name : {"wood.tga", "flat.dds"})
        {
            CAPTURE(name);
            const std::filesystem::path texture = project.assets / name;
            const engine::assets::TextureSettings before{.maximumSize = 2};
            project.changed.clear();

            REQUIRE(project.database.setTextureSettings(texture, before));
            REQUIRE(project.open(name));
            const std::ptrdiff_t cached = project.countCachedTextures();
            CHECK(document.getTiling() == TextureTiling::Repeat);

            document.setTiling(TextureTiling::Repeat);
            CHECK(project.changed.empty());

            document.setTiling(TextureTiling::OnlySideways);
            document.endFrame(false);
            document.setTiling(TextureTiling::Off);
            document.endFrame(false);
            CHECK(project.changed == std::vector{texture, texture});
            CHECK(document.getTiling() == TextureTiling::Off);
            CHECK(project.database.getTextureSettings(texture) == engine::assets::TextureSettings{.maximumSize = 2, .tiling = TextureTiling::Off});
            CHECK_FALSE(document.isLoading());

            document.getHistory().undo();
            CHECK(document.getTiling() == TextureTiling::OnlySideways);
            document.getHistory().undo();
            CHECK(project.database.getTextureSettings(texture) == before);
            document.getHistory().redo();
            CHECK(project.database.getTextureSettings(texture).tiling == TextureTiling::OnlySideways);
            CHECK_FALSE(document.isLoading());
            CHECK(project.countCachedTextures() == cached);

            REQUIRE(project.open(name));
            CHECK(document.getTiling() == TextureTiling::OnlySideways);
        }
    }

    TEST_CASE("Texture window: \"Always full size\" is saved and undone without reading the texture again")
    {
        TextureProject project;
        TextureDocument& document = project.document;

        const std::filesystem::path texture = project.assets / "wood.tga";
        REQUIRE(project.open("wood.tga"));
        CHECK_FALSE(document.isAlwaysFullSize());

        document.setAlwaysFullSize(false);
        CHECK(project.changed.empty());

        document.setAlwaysFullSize(true);
        document.endFrame(false);
        CHECK(project.changed == std::vector{texture});
        CHECK(document.isAlwaysFullSize());
        CHECK(project.database.getTextureSettings(texture) == engine::assets::TextureSettings{.alwaysFullSize = true});
        CHECK_FALSE(document.isLoading());

        document.getHistory().undo();
        CHECK_FALSE(document.isAlwaysFullSize());
        CHECK(project.database.getTextureSettings(texture) == engine::assets::TextureSettings{});

        document.getHistory().redo();
        REQUIRE(project.open("wood.tga"));
        CHECK(document.isAlwaysFullSize());
    }

    TEST_CASE("Texture window: a DDS file is used as it is")
    {
        TextureProject project;
        TextureDocument& document = project.document;

        const std::optional<TextureData> data = project.open("flat.dds");
        REQUIRE(data);
        CHECK(data->format == gpu::Format::BC5Unorm);
        CHECK(document.getInfo().levels == 1);
        CHECK(document.getKind() == TextureKind::Normal);
        CHECK_FALSE(document.canCompress());
        CHECK_FALSE(document.canFlipGreen());

        document.setCompressed(false);
        document.setGreenFlipped(true);
        CHECK(project.changed.empty());
        CHECK_FALSE(document.isLoading());
        CHECK_FALSE(std::filesystem::exists(engine::assets::getMetaPath(project.assets / "flat.dds")));
    }

    TEST_CASE("Texture window: a broken texture shows nothing and the next one still opens")
    {
        TextureProject project;

        CHECK_FALSE(project.open("broken.png"));
        CHECK(project.document.getInfo().levels == 0);
        CHECK(project.document.getInfo().fileBytes > 0);
        CHECK(project.document.getSizes().empty());
        CHECK(project.document.getChosenSize() == 0);
        CHECK(project.document.getMemoryBytes(true) == 0);

        CHECK(project.open("tiles.tga"));
        project.document.open(project.assets / "broken.png");
        CHECK(project.document.getSizes().empty());
        CHECK(project.open("bumps.tga"));
        CHECK(project.document.getInfo().levels == 3);
    }
} //namespace vlx::tests

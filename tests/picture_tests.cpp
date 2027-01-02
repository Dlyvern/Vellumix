#include "test_fire.hpp"
#include "test_folder.hpp"
#include "test_textures.hpp"

#include "asset_pictures.hpp"
#include "shown_pictures.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_reference.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/picture_cache.hpp"
#include "engine/assets/shader_graph.hpp"
#include "engine/assets/texture_picture.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/texture_tiling.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using namespace engine::assets;

    using Picture = std::shared_ptr<const ui::Bitmap>;

    static TexturePicture makePicture(uint32_t width, uint32_t height, TestPixel color)
    {
        TexturePicture picture{width, height, width * 2, height * 2};

        for(uint32_t i = 0; i < width * height; ++i)
            picture.pixels.insert(picture.pixels.end(), color.begin(), color.end());

        return picture;
    }

    static bool isColor(const std::vector<uint8_t>& pixels, TestPixel color)
    {
        constexpr int k_tolerance = 3;

        for(size_t i = 0; i < pixels.size(); ++i)
        {
            if(std::abs(pixels[i] - color[i % color.size()]) > k_tolerance)
                return false;
        }

        return !pixels.empty();
    }

    static uint64_t readContent(const std::filesystem::path& file, const TextureSettings& settings = {})
    {
        const PictureCache::Source source{file, settings};
        return PictureCache::readContent({&source, 1});
    }

    static std::vector<std::filesystem::path> findFiles(const std::filesystem::path& directory)
    {
        std::vector<std::filesystem::path> files;

        for(const auto& file : std::filesystem::recursive_directory_iterator(directory))
        {
            if(file.is_regular_file())
                files.push_back(file.path());
        }

        return files;
    }

    class PictureTester
    {
    public:
        static constexpr std::chrono::seconds k_longestWait{10};

        PictureTester()
        {
            std::filesystem::create_directories(assets);
            REQUIRE(database.scan(assets));
        }

        Picture step(const std::filesystem::path& asset)
        {
            pictures.update();
            pictures.request(asset);
            return pictures.find(asset);
        }

        Picture waitForOther(const std::filesystem::path& asset, const Picture& previous)
        {
            const auto end = std::chrono::steady_clock::now() + k_longestWait;

            while(std::chrono::steady_clock::now() < end)
            {
                if(const Picture picture = step(asset); picture != previous)
                    return picture;

                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }

            return previous;
        }

        Picture waitForNothing(const std::filesystem::path& asset)
        {
            constexpr int k_steps = 50;

            for(int i = 0; i < k_steps; ++i)
            {
                step(asset);
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }

            return pictures.find(asset);
        }

        editor::AssetPictures::Drawing waitForDrawing(const std::filesystem::path& asset)
        {
            const auto end = std::chrono::steady_clock::now() + k_longestWait;

            while(std::chrono::steady_clock::now() < end)
            {
                step(asset);

                if(std::optional<editor::AssetPictures::Drawing> drawing = pictures.takeDrawing())
                    return *std::move(drawing);

                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }

            FAIL("No drawing was asked for");
            return {};
        }

        TestFolder folder;
        std::filesystem::path assets{folder.getPath() / "assets"};
        core::ThreadPool threadPool{2};
        AssetDatabase database;
        editor::AssetPictures pictures{threadPool, database};
    };

    TEST_CASE("Pictures: a saved picture comes back with its holes")
    {
        const TestFolder folder;
        const std::filesystem::path assets = folder.getPath() / "assets";
        const std::filesystem::path wall = writeTga(assets / "wall.tga", 1, {{1, 2, 3, 255}});
        const PictureCache cache(folder.getPath() / "cache", assets);

        TexturePicture picture = makePicture(8, 4, {200, 100, 50, 255});
        const TexturePicture holes = makePicture(4, 4, {0, 0, 0, 0});

        for(size_t row = 0; row < 4; ++row)
            std::copy_n(holes.pixels.begin(), 16, picture.pixels.begin() + static_cast<std::ptrdiff_t>(row * 32));

        CHECK_FALSE(cache.load(wall, 7));
        REQUIRE(cache.save(wall, 7, picture));
        CHECK_FALSE(cache.load(wall, 8));

        const std::optional<TexturePicture> loaded = cache.load(wall, 7);
        REQUIRE(loaded);
        CHECK(loaded->width == 8);
        CHECK(loaded->height == 4);
        CHECK(loaded->sourceWidth == 16);
        CHECK(loaded->sourceHeight == 8);
        REQUIRE(loaded->pixels.size() == picture.pixels.size());
        CHECK(isColor({loaded->pixels.begin(), loaded->pixels.begin() + 16}, {0, 0, 0, 0}));
        CHECK(isColor({loaded->pixels.begin() + 16, loaded->pixels.begin() + 32}, {200, 100, 50, 255}));

        CHECK_FALSE(cache.save(folder.getPath() / "outside.tga", 7, picture));
        CHECK_FALSE(cache.load(folder.getPath() / "outside.tga", 7));
    }

    TEST_CASE("Pictures: a picture with uneven sides is kept too")
    {
        const TestFolder folder;
        const std::filesystem::path assets = folder.getPath() / "assets";
        const PictureCache cache(folder.getPath() / "cache", assets);

        for(const auto& [width, height] : {std::pair(1u, 1u), std::pair(7u, 3u), std::pair(255u, 2u)})
        {
            CAPTURE(width);
            REQUIRE(cache.save(assets / "strip.tga", width, makePicture(width, height, {10, 200, 30, 255})));

            const std::optional<TexturePicture> loaded = cache.load(assets / "strip.tga", width);
            REQUIRE(loaded);
            CHECK(loaded->width == width);
            CHECK(loaded->height == height);
            CHECK(loaded->pixels.size() == size_t{width} * height * 4);
            CHECK(isColor(loaded->pixels, {10, 200, 30, 255}));
        }
    }

    TEST_CASE("Pictures: a damaged file is not shown")
    {
        const TestFolder folder;
        const std::filesystem::path assets = folder.getPath() / "assets";
        const std::filesystem::path wall = writeTga(assets / "wall.tga", 1, {{1, 2, 3, 255}});
        const PictureCache cache(folder.getPath() / "cache", assets);
        REQUIRE(cache.save(wall, 7, makePicture(16, 16, {200, 100, 50, 255})));

        const std::vector<std::filesystem::path> files = findFiles(folder.getPath() / "cache");
        REQUIRE(files.size() == 1);
        const uint64_t size = std::filesystem::file_size(files.front());

        for(const uint64_t shorter : {size - 1, size / 2, uint64_t{10}, uint64_t{0}})
        {
            std::filesystem::resize_file(files.front(), shorter);
            CHECK_FALSE(cache.load(wall, 7));
        }
    }

    TEST_CASE("Pictures: only pictures of files that are gone are removed")
    {
        const TestFolder folder;
        const std::filesystem::path assets = folder.getPath() / "assets";
        const std::filesystem::path wall = writeTga(assets / "wall.tga", 1, {{1, 2, 3, 255}});
        const std::filesystem::path floor = writeTga(assets / "rooms/floor.tga", 1, {{1, 2, 3, 255}});
        const PictureCache cache(folder.getPath() / "cache", assets);

        CHECK(cache.removeOutdated() == 0);
        REQUIRE(cache.save(wall, 1, makePicture(4, 4, {9, 9, 9, 255})));
        REQUIRE(cache.save(floor, 1, makePicture(4, 4, {9, 9, 9, 255})));
        REQUIRE(cache.save(floor, 2, makePicture(4, 4, {9, 9, 9, 255})));
        CHECK(findFiles(folder.getPath() / "cache").size() == 2);
        CHECK(cache.removeOutdated() == 0);

        std::filesystem::remove(floor);
        CHECK(cache.removeOutdated() == 1);
        CHECK(cache.load(wall, 1));
        CHECK_FALSE(cache.load(floor, 2));
    }

    TEST_CASE("Pictures: the content number changes with the files and their settings")
    {
        const TestFolder folder;
        const std::filesystem::path wall = writeTga(folder.getPath() / "wall.tga", 1, {{1, 2, 3, 255}});
        const std::filesystem::path floor = writeTga(folder.getPath() / "floor.tga", 1, {{1, 2, 3, 255}});
        std::filesystem::last_write_time(floor, std::filesystem::last_write_time(wall));

        const uint64_t content = readContent(wall);
        CHECK(readContent(wall) == content);
        CHECK(readContent(floor) != content);
        CHECK(readContent(folder.getPath() / "missing.tga") != content);
        CHECK(readContent(wall, {.compressed = false}) != content);
        CHECK(readContent(wall, {.flipGreen = true}) != content);
        CHECK(readContent(wall, {.maximumSize = 256}) != content);
        CHECK(readContent(wall, {.tiling = gpu::TextureTiling::Off}) != content);

        const std::vector<PictureCache::Source> both{{wall, {}}, {floor, {}}};
        const std::vector<PictureCache::Source> turned{{floor, {}}, {wall, {}}};
        CHECK(PictureCache::readContent(both) != content);
        CHECK(PictureCache::readContent(both) != PictureCache::readContent(turned));

        std::filesystem::last_write_time(wall, std::filesystem::last_write_time(wall) + std::chrono::minutes(1));
        CHECK(readContent(wall) != content);
    }

    TEST_CASE("Pictures: only the small mipmaps of a DDS file are used")
    {
        constexpr uint8_t k_side = 64;
        constexpr uint8_t k_tilt = 100;

        const TestFolder folder;
        TexturePicture picture;
        REQUIRE(loadTexturePicture(writeFlatNormal(folder.getPath() / "full.dds", k_tilt, k_side, 7), 16, picture));
        CHECK(picture.width == 16);
        CHECK(picture.height == 16);
        CHECK(picture.sourceWidth == 64);
        CHECK(picture.sourceHeight == 64);
        CHECK(picture.pixels.at(0) == k_tilt + 2);

        REQUIRE(loadTexturePicture(writeFlatNormal(folder.getPath() / "half.dds", k_tilt, k_side, 2), 16, picture));
        CHECK(picture.width == 16);
        CHECK(picture.sourceWidth == 64);
        CHECK(picture.pixels.at(0) == k_tilt + 1);

        REQUIRE(loadTexturePicture(writeFlatNormal(folder.getPath() / "single.dds", k_tilt, k_side, 1), 16, picture));
        CHECK(picture.width == 16);
        CHECK(picture.sourceWidth == 64);
        CHECK(picture.pixels.at(0) == k_tilt);
    }

    TEST_CASE("Pictures: a changed texture keeps its old picture until the new one is there")
    {
        PictureTester tester;
        const std::filesystem::path wall = writeTga(tester.assets / "wall.tga", 2, {{255, 0, 0, 255}, {255, 0, 0, 255}});

        CHECK_FALSE(tester.step(wall));
        const Picture red = tester.waitForOther(wall, nullptr);
        REQUIRE(red);
        CHECK(red->getWidth() == 2);
        CHECK(red->getHeight() == 1);
        CHECK(isColor(red->getPixels(), {255, 0, 0, 255}));
        CHECK(findFiles(tester.database.getCacheDirectory() / "pictures").size() == 1);

        tester.pictures.refresh();
        CHECK(tester.waitForNothing(wall) == red);

        writeTga(wall, 1, {{0, 255, 0, 255}, {0, 255, 0, 255}, {0, 255, 0, 255}});
        CHECK(tester.waitForNothing(wall) == red);

        tester.pictures.refresh();
        CHECK(tester.step(wall) == red);

        const Picture green = tester.waitForOther(wall, red);
        REQUIRE(green);
        CHECK(green->getHeight() == 3);
        CHECK(isColor(green->getPixels(), {0, 255, 0, 255}));

        tester.pictures.clear();
        CHECK_FALSE(tester.pictures.find(wall));
    }

    TEST_CASE("Pictures: a picture that is already saved is not made again")
    {
        PictureTester tester;
        const std::filesystem::path wall = writeTga(tester.assets / "wall.tga", 1, {{255, 0, 0, 255}});
        const PictureCache cache(tester.database.getCacheDirectory(), tester.assets);
        REQUIRE(cache.save(wall, readContent(wall), makePicture(4, 4, {0, 0, 255, 255})));

        const Picture blue = tester.waitForOther(wall, nullptr);
        REQUIRE(blue);
        CHECK(isColor(blue->getPixels(), {0, 0, 255, 255}));
    }

    TEST_CASE("Pictures: a broken texture has no picture until it is repaired")
    {
        PictureTester tester;
        const std::filesystem::path wall = tester.folder.write("assets/wall.tga", "no picture");
        CHECK_FALSE(tester.waitForNothing(wall));

        writeTga(wall, 1, {{255, 0, 0, 255}});
        REQUIRE(tester.database.scan(tester.assets));
        CHECK(tester.waitForOther(wall, nullptr));

        tester.folder.write("assets/wall.tga", "broken again");
        tester.pictures.refresh();
        CHECK_FALSE(tester.waitForNothing(wall));
    }

    TEST_CASE("Pictures: pictures that nobody looked at for long are forgotten")
    {
        PictureTester tester;
        const std::filesystem::path first = writeTga(tester.assets / "first.tga", 1, {{255, 0, 0, 255}});
        const std::filesystem::path second = writeTga(tester.assets / "second.tga", 1, {{255, 0, 0, 255}});
        REQUIRE(tester.waitForOther(first, nullptr));
        REQUIRE(tester.waitForOther(second, nullptr));

        for(size_t i = 0; i < editor::AssetPictures::k_unseenPictures; ++i)
        {
            CHECK(tester.pictures.find(first));
            tester.step(tester.assets / std::format("missing_{}.tga", i));
        }

        CHECK(tester.waitForNothing(second));
        CHECK_FALSE(tester.pictures.find(first));
        CHECK(tester.waitForOther(first, nullptr));
    }

    TEST_CASE("Pictures: a material is drawn once and then read from the disk")
    {
        PictureTester tester;
        writeTga(tester.assets / "wall.tga", 1, {{1, 2, 3, 255}});

        MaterialFile material;
        material.roughness = 0.25f;
        material.baseColorTexture = AssetReference{{}, "wall.tga"};
        const std::filesystem::path brick = tester.assets / "brick.vlxmaterial";
        REQUIRE(saveMaterial(brick, material));
        REQUIRE(tester.database.scan(tester.assets));

        const editor::AssetPictures::Drawing drawing = tester.waitForDrawing(brick);
        CHECK(drawing.asset == brick);
        CHECK(drawing.material == material);
        CHECK_FALSE(tester.pictures.find(brick));
        CHECK_FALSE(tester.pictures.takeDrawing());

        tester.waitForNothing(brick);
        CHECK_FALSE(tester.pictures.takeDrawing());

        tester.pictures.finishDrawing(drawing, makePicture(4, 4, {0, 0, 255, 255}));
        const Picture blue = tester.pictures.find(brick);
        REQUIRE(blue);
        CHECK(isColor(blue->getPixels(), {0, 0, 255, 255}));

        tester.pictures.refresh();
        CHECK(tester.waitForNothing(brick) == blue);
        CHECK_FALSE(tester.pictures.takeDrawing());

        tester.pictures.clear();
        const Picture saved = tester.waitForOther(brick, nullptr);
        REQUIRE(saved);
        CHECK(isColor(saved->getPixels(), {0, 0, 255, 255}));
        CHECK_FALSE(tester.pictures.takeDrawing());
    }

    TEST_CASE("Pictures: a material is drawn again when it or one of its textures changes")
    {
        PictureTester tester;
        const std::filesystem::path wall = writeTga(tester.assets / "wall.tga", 1, {{1, 2, 3, 255}});

        MaterialFile material;
        material.normalTexture = AssetReference{{}, "wall.tga"};
        const std::filesystem::path brick = tester.assets / "brick.vlxmaterial";
        REQUIRE(saveMaterial(brick, material));
        REQUIRE(tester.database.scan(tester.assets));

        tester.pictures.finishDrawing(tester.waitForDrawing(brick), makePicture(4, 4, {0, 0, 255, 255}));
        const Picture blue = tester.pictures.find(brick);
        REQUIRE(blue);

        const auto isDrawnAgain = [&]
        {
            tester.pictures.refresh();
            const editor::AssetPictures::Drawing drawing = tester.waitForDrawing(brick);
            CHECK(tester.pictures.find(brick) == blue);
            tester.pictures.finishDrawing(drawing, std::nullopt);
            CHECK_FALSE(tester.pictures.find(brick));
            tester.pictures.clear();
            CHECK(tester.waitForDrawing(brick).content == drawing.content);
            tester.pictures.clear();
        };

        SUBCASE("the material")
        {
            material.color = {1.0f, 0.0f, 0.0f, 1.0f};
            material.subsurface = 0.125f;
            REQUIRE(saveMaterial(brick, material));
            isDrawnAgain();
        }

        SUBCASE("the texture file")
        {
            writeTga(wall, 1, {{1, 2, 3, 255}, {1, 2, 3, 255}});
            isDrawnAgain();
        }

        SUBCASE("the texture settings")
        {
            REQUIRE(tester.database.setTextureSettings(wall, {.flipGreen = true}));
            isDrawnAgain();
        }

        SUBCASE("a texture that is gone")
        {
            std::filesystem::remove(wall);
            REQUIRE(tester.database.scan(tester.assets));
            isDrawnAgain();
        }
    }

    TEST_CASE("Pictures: a material with boxes is drawn again when a texture of its boxes changes")
    {
        PictureTester tester;
        const std::filesystem::path wall = writeTga(tester.assets / "wall.tga", 1, {{1, 2, 3, 255}});

        MaterialFile material;
        material.shader.emplace();
        const uint32_t texture = material.shader->add({.type = ShaderNodeType::Texture, .texture = AssetReference{{}, "wall.tga"}});
        material.shader->join({{texture}, {ShaderGraph::k_surface, static_cast<uint32_t>(SurfaceInput::BaseColor)}});
        const std::filesystem::path brick = tester.assets / "brick.vlxmaterial";
        REQUIRE(saveMaterial(brick, material));
        REQUIRE(tester.database.scan(tester.assets));

        const editor::AssetPictures::Drawing drawing = tester.waitForDrawing(brick);
        CHECK(drawing.material == material);
        tester.pictures.finishDrawing(drawing, makePicture(4, 4, {0, 0, 255, 255}));

        writeTga(wall, 1, {{1, 2, 3, 255}, {1, 2, 3, 255}});
        tester.pictures.refresh();
        CHECK(tester.waitForDrawing(brick).content != drawing.content);
    }

    TEST_CASE("Pictures: a child material is drawn again when its parent changes")
    {
        constexpr math::Vec3 k_blue{0.0f, 0.0f, 1.0f};

        PictureTester tester;
        const std::filesystem::path parent = tester.assets / "fire.vlxmaterial";
        const std::filesystem::path child = tester.assets / "blue.vlxmaterial";
        MaterialFile fire = makeFire();
        REQUIRE(saveMaterial(parent, fire));
        REQUIRE(saveMaterial(child, makeChild(fire, {{}, "fire.vlxmaterial"}, k_blue)));
        REQUIRE(tester.database.scan(tester.assets));

        const editor::AssetPictures::Drawing drawing = tester.waitForDrawing(child);
        CHECK(getBox(drawing.material, "Fire color").color == k_blue);
        tester.pictures.finishDrawing(drawing, makePicture(4, 4, {0, 0, 255, 255}));

        fire.shader->findNamed("Dissolve")->number = 0.125f;
        REQUIRE(saveMaterial(parent, fire));
        tester.pictures.refresh();

        const editor::AssetPictures::Drawing second = tester.waitForDrawing(child);
        CHECK(second.content != drawing.content);
        CHECK(getBox(second.material, "Dissolve").number == 0.125f);
        CHECK(getBox(second.material, "Fire color").color == k_blue);
    }

    TEST_CASE("Pictures: a picture without the boxes of its material is shown, but not kept on the disk")
    {
        PictureTester tester;
        const std::filesystem::path brick = tester.assets / "brick.vlxmaterial";
        REQUIRE(saveMaterial(brick, {}));

        editor::AssetPictures::Drawing drawing = tester.waitForDrawing(brick);
        drawing.isStandIn = true;
        tester.pictures.finishDrawing(drawing, makePicture(4, 4, {0, 0, 255, 255}));
        const Picture shown = tester.pictures.find(brick);
        CHECK(shown);

        tester.pictures.refresh();
        CHECK(tester.waitForNothing(brick) == shown);

        tester.pictures.clear();
        CHECK(tester.waitForDrawing(brick).content == drawing.content);
    }

    TEST_CASE("Pictures: a material that changes while it is drawn is drawn again")
    {
        PictureTester tester;
        const std::filesystem::path brick = tester.assets / "brick.vlxmaterial";
        REQUIRE(saveMaterial(brick, {}));

        const editor::AssetPictures::Drawing drawing = tester.waitForDrawing(brick);

        MaterialFile material;
        material.roughness = 0.25f;
        REQUIRE(saveMaterial(brick, material));
        tester.pictures.refresh();
        tester.pictures.finishDrawing(drawing, makePicture(4, 4, {0, 0, 255, 255}));
        CHECK(tester.pictures.find(brick));

        CHECK(tester.waitForDrawing(brick).material == material);
    }

    TEST_CASE("Pictures: a material that nobody looks at any more is not drawn")
    {
        PictureTester tester;
        const std::filesystem::path brick = tester.assets / "brick.vlxmaterial";
        const std::filesystem::path broken = tester.folder.write("assets/broken.vlxmaterial", "no material");
        REQUIRE(saveMaterial(brick, {}));

        CHECK_FALSE(tester.waitForNothing(broken));
        CHECK_FALSE(tester.pictures.takeDrawing());

        tester.waitForNothing(brick);
        tester.waitForNothing(broken);
        CHECK_FALSE(tester.pictures.takeDrawing());

        CHECK(tester.waitForDrawing(brick).asset == brick);
    }

    TEST_CASE("Pictures: a list holds only the pictures of the rows that can be seen")
    {
        class Row
        {
        public:
            explicit Row(size_t id) : m_id(id) {}

            void setBitmap(Picture picture)
            {
                m_picture = std::move(picture);
            }

            uint64_t getId() const
            {
                return m_id;
            }

            bool hasPicture() const
            {
                return m_picture != nullptr;
            }

        private:
            size_t m_id{0};
            Picture m_picture;
        };

        class List
        {
        public:
            void show(size_t first, size_t count)
            {
                m_first = first;
                m_count = count;
            }

            std::vector<Row*> getVisibleItems()
            {
                std::vector<Row*> visible;

                for(size_t i = m_first; i < m_first + m_count; ++i)
                    visible.push_back(&m_rows.at(i));

                return visible;
            }

            Row& getItem(size_t index)
            {
                return m_rows.at(index);
            }

            std::string describe() const
            {
                std::string text;

                for(const Row& row : m_rows)
                    text += row.hasPicture() ? 'x' : '-';

                return text;
            }

        private:
            std::vector<Row> m_rows{Row(0), Row(1), Row(2), Row(3), Row(4)};
            size_t m_first{0};
            size_t m_count{0};
        };

        PictureTester tester;
        std::vector<std::filesystem::path> files;

        for(size_t i = 0; i < 5; ++i)
        {
            files.push_back(writeTga(tester.assets / std::format("{}.tga", i), 1, {{255, 0, 0, 255}}));
            REQUIRE(tester.waitForOther(files.back(), nullptr));
        }

        List list;
        editor::ShownPictures shown;
        const auto update = [&] { shown.update(list, tester.pictures, [&files](size_t index) { return index != 3 ? &files[index] : nullptr; }); };

        list.show(0, 2);
        update();
        CHECK(list.describe() == "xx---");

        list.show(1, 4);
        update();
        CHECK(list.describe() == "-xx-x");

        shown.clear(list);
        CHECK(list.describe() == "-----");

        update();
        shown.forget();
        list.show(0, 1);
        update();
        CHECK(list.describe() == "xxx-x");
    }
} //namespace vlx::tests

#include "game_build.hpp"
#include "game_icon.hpp"
#include "test_folder.hpp"
#include "test_textures.hpp"

#include "vellumix/platform/process.hpp"
#include "vellumix/platform/program_icon.hpp"

#include <doctest/doctest.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#endif

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <utility>
#include <vector>

namespace vlx::tests
{
    static std::vector<uint8_t> makePixels(size_t count, const TestPixel& pixel)
    {
        std::vector<uint8_t> pixels;

        for(size_t i = 0; i < count; ++i)
            pixels.insert(pixels.end(), pixel.begin(), pixel.end());

        return pixels;
    }

    static TestPixel getPixel(const platform::IconPicture& picture, uint32_t x, uint32_t y)
    {
        TestPixel pixel{};
        std::copy_n(picture.pixels.begin() + static_cast<std::ptrdiff_t>((size_t{y} * picture.side + x) * 4), 4, pixel.begin());
        return pixel;
    }

    TEST_CASE("Game icon: a picture that already has the right size stays as it is")
    {
        std::vector<uint8_t> pixels;

        for(int i = 0; i < 256; ++i)
            pixels.insert(pixels.end(), {static_cast<uint8_t>(i), static_cast<uint8_t>(255 - i), static_cast<uint8_t>(i * 7), 255});

        const platform::IconPicture picture = editor::GameIcon::makePicture(pixels, 16, 16, 16);
        CHECK(picture.side == 16);
        CHECK(picture.pixels == pixels);
    }

    TEST_CASE("Game icon: one color stays the same color up to the edge, smaller and larger")
    {
        const TestPixel color{200, 90, 12, 255};
        const std::vector<uint8_t> pixels = makePixels(50 * 50, color);

        for(const uint32_t side : {16u, 48u, 64u, 256u})
            CHECK(editor::GameIcon::makePicture(pixels, 50, 50, side).pixels == makePixels(size_t{side} * side, color));
    }

    TEST_CASE("Game icon: the hidden color of transparent places never shows")
    {
        const TestPixel red{255, 0, 0, 255};
        const TestPixel hiddenGreen{0, 255, 0, 0};
        std::vector<uint8_t> pixels;

        for(int y = 0; y < 64; ++y)
        {
            for(int x = 0; x < 64; ++x)
            {
                const TestPixel& pixel = x + y < 60 ? red : hiddenGreen;
                pixels.insert(pixels.end(), pixel.begin(), pixel.end());
            }
        }

        const platform::IconPicture picture = editor::GameIcon::makePicture(pixels, 64, 64, 20);
        bool hasSoftEdge = false;

        for(uint32_t y = 0; y < 20; ++y)
        {
            for(uint32_t x = 0; x < 20; ++x)
            {
                const TestPixel pixel = getPixel(picture, x, y);
                hasSoftEdge = hasSoftEdge || (pixel[3] > 0 && pixel[3] < 255);
                CHECK(pixel[1] == 0);

                if(pixel[3] > 0)
                    CHECK(pixel[0] == 255);
            }
        }

        CHECK(hasSoftEdge);
        CHECK(getPixel(picture, 0, 0) == red);
        CHECK(getPixel(picture, 19, 19)[3] == 0);
    }

    TEST_CASE("Game icon: a picture that is not square keeps its shape in the middle")
    {
        const TestPixel blue{0, 0, 255, 255};
        const platform::IconPicture wide = editor::GameIcon::makePicture(makePixels(40 * 20, blue), 40, 20, 32);
        const platform::IconPicture tall = editor::GameIcon::makePicture(makePixels(20 * 40, blue), 20, 40, 32);

        for(uint32_t i = 0; i < 32; ++i)
        {
            const uint8_t expected = i >= 8 && i < 24 ? 255 : 0;
            CHECK(getPixel(wide, 5, i)[3] == expected);
            CHECK(getPixel(tall, i, 5)[3] == expected);
        }

        CHECK(editor::GameIcon::makePicture(makePixels(1000, blue), 1000, 1, 16).pixels.size() == 16 * 16 * 4);
    }

    TEST_CASE("Game icon: a file becomes all sizes of Windows, a file that is no picture none")
    {
        const TestFolder folder;
        const TestPixel color{10, 20, 30, 255};

        const editor::GameIcon icon = editor::GameIcon::load(writeTga(folder.getPath() / "icon.tga", 8, std::vector<TestPixel>(8 * 4, color)));
        CHECK(icon.sourceWidth == 8);
        CHECK(icon.sourceHeight == 4);
        REQUIRE(icon.pictures.size() == 14);
        CHECK(icon.pictures.front().side == 16);
        CHECK(icon.pictures.back().side == 256);
        CHECK(getPixel(icon.pictures.back(), 128, 128) == color);

        CHECK(editor::GameIcon::load(folder.write("broken.png", "no picture")).pictures.empty());
        CHECK(editor::GameIcon::load(folder.getPath() / "missing.png").pictures.empty());
    }

    TEST_CASE("Game icon: a program that can not take the icon is told, the game stays complete")
    {
        const TestFolder folder;
        const std::filesystem::path target = folder.getPath() / "Windows";
        const editor::GameProgram program{folder.write("bin/vellumix_game.exe", "game"), {}};
        folder.write("bin/shaders/tonemap.frag.spv", "shader");
        folder.write("bin/fonts/Roboto-Medium.ttf", "font");
        folder.write("bin/game_files/licenses.txt", "licenses");

        const std::vector<platform::IconPicture> icon{{16, makePixels(16 * 16, {1, 2, 3, 255})}};
        const editor::GameBuild build = editor::buildGame(program, "Game", target, icon);

        CHECK(build.error == "");
        CHECK(build.program == target / "Game.exe");
        CHECK(build.warning == "The game has no icon, it could not be written. The log says why.");
        CHECK(std::filesystem::exists(target / "licenses.txt"));
        CHECK(editor::buildGame(program, "Game", target).warning == "");
    }

#ifdef _WIN32
    static std::vector<uint8_t> readIcon(HMODULE program, int side)
    {
        std::vector<uint8_t> pixels(static_cast<size_t>(side) * side * 4);
        const auto icon = static_cast<HICON>(LoadImageW(program, L"GLFW_ICON", IMAGE_ICON, side, side, LR_DEFAULTCOLOR));
        ICONINFO info{};

        if(!icon || !GetIconInfo(icon, &info))
            return {};

        BITMAPINFO layout{};
        layout.bmiHeader.biSize = sizeof(layout.bmiHeader);
        layout.bmiHeader.biWidth = side;
        layout.bmiHeader.biHeight = -side;
        layout.bmiHeader.biPlanes = 1;
        layout.bmiHeader.biBitCount = 32;

        const HDC screen = GetDC(nullptr);
        const int rows = GetDIBits(screen, info.hbmColor, 0, static_cast<UINT>(side), pixels.data(), &layout, DIB_RGB_COLORS);
        ReleaseDC(nullptr, screen);
        DeleteObject(info.hbmColor);
        DeleteObject(info.hbmMask);
        DestroyIcon(icon);

        for(size_t i = 0; i < pixels.size(); i += 4)
            std::swap(pixels[i], pixels[i + 2]);

        return rows == side ? pixels : std::vector<uint8_t>();
    }

    TEST_CASE("Game icon: Windows finds every size in the program, also after a second icon")
    {
        const TestFolder folder;
        const std::filesystem::path program = folder.getPath() / u8"\u00FC \u041F.exe";
        std::filesystem::copy_file(platform::getExecutablePath(), program);

        for(const uint8_t shade : {uint8_t{40}, uint8_t{90}})
        {
            std::vector<platform::IconPicture> pictures;

            for(const uint32_t side : {16u, 20u, 48u, 256u})
            {
                std::vector<uint8_t> pixels = makePixels(size_t{side} * side, {shade, static_cast<uint8_t>(side / 2), 200, 255});
                pixels[0] = 250;
                pictures.push_back({side, std::move(pixels)});
            }

            REQUIRE(platform::setProgramIcon(program, pictures));
            const HMODULE module = LoadLibraryExW(program.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE);
            REQUIRE(module);

            for(const platform::IconPicture& picture : pictures)
                CHECK(readIcon(module, static_cast<int>(picture.side)) == picture.pixels);

            FreeLibrary(module);
        }

        CHECK(!platform::setProgramIcon(program, std::vector<platform::IconPicture>{{300, {}}}));
        CHECK(!platform::setProgramIcon(folder.getPath() / "missing.exe", std::vector<platform::IconPicture>{{1, {1, 2, 3, 255}}}));
    }
#endif
} //namespace vlx::tests

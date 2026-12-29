#ifndef VLX_TESTS_TEST_TEXTURES_HPP
#define VLX_TESTS_TEST_TEXTURES_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace vlx::tests
{
    using TestPixel = std::array<uint8_t, 4>;

    inline std::filesystem::path writeBytes(const std::filesystem::path& path, const std::vector<uint8_t>& bytes)
    {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        return path;
    }

    inline std::filesystem::path writeTga(const std::filesystem::path& path, uint8_t width, const std::vector<TestPixel>& pixels)
    {
        constexpr uint8_t k_trueColor = 2;
        constexpr uint8_t k_bits = 32;
        constexpr uint8_t k_topToBottom = 0x28;

        const auto height = static_cast<uint8_t>(pixels.size() / width);
        std::vector<uint8_t> bytes{0, 0, k_trueColor, 0, 0, 0, 0, 0, 0, 0, 0, 0, width, 0, height, 0, k_bits, k_topToBottom};

        for(const TestPixel& pixel : pixels)
            bytes.insert(bytes.end(), {pixel[2], pixel[1], pixel[0], pixel[3]});

        return writeBytes(path, bytes);
    }

    inline std::filesystem::path writeFlatNormal(const std::filesystem::path& path, uint8_t tilt = 128, uint8_t side = 4, uint8_t levels = 1)
    {
        constexpr size_t k_headerSize = 128;
        constexpr int k_blockSide = 4;

        std::vector<uint8_t> bytes(k_headerSize);
        const auto put = [&bytes](size_t offset, const std::vector<uint8_t>& values) { std::ranges::copy(values, bytes.begin() + static_cast<std::ptrdiff_t>(offset)); };

        put(0, {'D', 'D', 'S', ' ', 124});
        put(12, {side});
        put(16, {side});
        put(28, {levels});
        put(76, {32});
        put(80, {4});
        put(84, {'A', 'T', 'I', '2'});

        for(int level = 0; level < levels; ++level)
        {
            const int columns = std::max(1, (side >> level) / k_blockSide);
            const auto value = static_cast<uint8_t>(tilt + level);

            for(int part = 0; part < columns * columns * 2; ++part)
                bytes.insert(bytes.end(), {value, value, 0, 0, 0, 0, 0, 0});
        }

        return writeBytes(path, bytes);
    }
} //namespace vlx::tests

#endif //VLX_TESTS_TEST_TEXTURES_HPP

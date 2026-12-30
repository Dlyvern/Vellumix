#include "test_folder.hpp"

#include "pipeline_file.hpp"

#include <doctest/doctest.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <vector>

namespace vlx::tests
{
    using gpu::GraphicsDriver;
    using gpu::PipelineFile;

    static GraphicsDriver makeDriver()
    {
        return {.vendor = 0x10de, .card = 0x2d58, .version = 7, .cacheId = {1, 2, 3}};
    }

    static std::vector<std::byte> makeData(size_t size)
    {
        std::vector<std::byte> data(size);

        for(size_t i = 0; i < size; ++i)
            data[i] = static_cast<std::byte>(i * 7);

        return data;
    }

    static void changeByte(const std::filesystem::path& path, std::streamoff position)
    {
        std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
        file.seekg(position);
        const char old = static_cast<char>(file.get());
        file.seekp(position);
        file.put(static_cast<char>(old + 1));
    }

    TEST_CASE("Saved pipelines: what is written comes back")
    {
        const TestFolder folder;
        const PipelineFile file(folder.getPath() / "new" / "folder", makeDriver());
        CHECK(file.read().empty());

        for(const size_t size : {size_t{1}, size_t{8}, size_t{1003}})
        {
            CHECK(file.write(makeData(size)));
            CHECK(file.read() == makeData(size));
        }

        CHECK(PipelineFile(folder.getPath() / "new" / "folder", makeDriver()).read() == makeData(1003));
        CHECK(std::distance(std::filesystem::directory_iterator(folder.getPath() / "new" / "folder"), {}) == 1);
    }

    TEST_CASE("Saved pipelines: every graphics card has its own file")
    {
        const TestFolder folder;
        GraphicsDriver other = makeDriver();
        other.card = 0x15bf;

        const PipelineFile file(folder.getPath(), makeDriver());
        const PipelineFile otherFile(folder.getPath(), other);
        CHECK(file.getPath() != otherFile.getPath());

        CHECK(file.write(makeData(100)));
        CHECK(otherFile.read().empty());
        CHECK(otherFile.write(makeData(50)));
        CHECK(file.read() == makeData(100));
    }

    TEST_CASE("Saved pipelines: a new driver starts again")
    {
        const TestFolder folder;
        GraphicsDriver newVersion = makeDriver();
        newVersion.version = 8;
        GraphicsDriver newCacheId = makeDriver();
        newCacheId.cacheId[15] = 1;

        CHECK(PipelineFile(folder.getPath(), makeDriver()).write(makeData(100)));
        CHECK(PipelineFile(folder.getPath(), newVersion).read().empty());
        CHECK(PipelineFile(folder.getPath(), newCacheId).read().empty());
        CHECK(PipelineFile(folder.getPath(), makeDriver()).read() == makeData(100));
    }

    TEST_CASE("Saved pipelines: a damaged file is never given to the driver")
    {
        const TestFolder folder;
        const PipelineFile file(folder.getPath(), makeDriver());
        REQUIRE(file.write(makeData(1000)));

        const auto size = static_cast<std::streamoff>(std::filesystem::file_size(file.getPath()));

        for(const std::streamoff position : {std::streamoff{0}, std::streamoff{4}, std::streamoff{20}, std::streamoff{40}, std::streamoff{48}, size - 1000, size - 500, size - 1})
        {
            CAPTURE(position);
            REQUIRE(file.write(makeData(1000)));
            changeByte(file.getPath(), position);
            CHECK(file.read().empty());
        }

        REQUIRE(file.write(makeData(1000)));
        std::filesystem::resize_file(file.getPath(), size - 1);
        CHECK(file.read().empty());

        std::filesystem::resize_file(file.getPath(), 10);
        CHECK(file.read().empty());

        std::filesystem::resize_file(file.getPath(), 0);
        CHECK(file.read().empty());
    }

    TEST_CASE("Saved pipelines: a file that has become too big starts again")
    {
        const TestFolder folder;
        const PipelineFile file(folder.getPath(), makeDriver());

        CHECK(file.write(makeData(PipelineFile::k_largestSize + 1)));
        CHECK(file.read().empty());
    }
} //namespace vlx::tests

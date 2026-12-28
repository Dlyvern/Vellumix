#ifndef VLX_TESTS_TEST_FOLDER_HPP
#define VLX_TESTS_TEST_FOLDER_HPP

#include <filesystem>
#include <format>
#include <fstream>
#include <random>
#include <string_view>
#include <system_error>

namespace vlx::tests
{
    class TestFolder
    {
    public:
        TestFolder() : m_path(std::filesystem::temp_directory_path() / std::format("vellumix_tests_{}", std::random_device{}()))
        {
            std::filesystem::create_directories(m_path);
        }

        ~TestFolder()
        {
            std::error_code error;
            std::filesystem::remove_all(m_path, error);
        }

        TestFolder(const TestFolder&) = delete;
        TestFolder& operator=(const TestFolder&) = delete;

        std::filesystem::path write(const std::filesystem::path& name, std::string_view text) const
        {
            const std::filesystem::path file = m_path / name;
            std::filesystem::create_directories(file.parent_path());
            std::ofstream(file) << text;
            return file;
        }

        const std::filesystem::path& getPath() const
        {
            return m_path;
        }

    private:
        std::filesystem::path m_path;
    };
} //namespace vlx::tests

#endif //VLX_TESTS_TEST_FOLDER_HPP

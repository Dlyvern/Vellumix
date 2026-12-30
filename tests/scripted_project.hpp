#ifndef VLX_TESTS_SCRIPTED_PROJECT_HPP
#define VLX_TESTS_SCRIPTED_PROJECT_HPP

#include "test_folder.hpp"

#include "vellumix/platform/process.hpp"
#include "vellumix/platform/shared_library.hpp"
#include "vellumix/project/project.hpp"

#include <filesystem>
#include <string>
#include <string_view>

namespace vlx::tests
{
    inline const std::filesystem::path k_testGame = platform::getExecutableDirectory() / platform::SharedLibrary::getFileName("vellumix_test_game");

    class ScriptedProject
    {
    public:
        ScriptedProject()
        {
            project.name = "Test";
            project.libraries = {"game"};
            project.file = folder.getPath() / "test.vlxproject";
            setEngine("test");
            build();
        }

        void setEngine(std::string_view headers) const
        {
            folder.write("sdk/library_build.cpp", "return \"VellumixGameLibrary:Test:" + std::string(headers) + ";\";");
        }

        void build() const
        {
            std::filesystem::create_directories(built.parent_path());
            std::filesystem::copy_file(k_testGame, built, std::filesystem::copy_options::overwrite_existing);
        }

        bool hasCopies() const
        {
            const std::filesystem::path copies = project.getLibrariesDirectory() / "loaded";
            return std::filesystem::exists(copies) && !std::filesystem::is_empty(copies);
        }

        const TestFolder folder;
        project::Project project;
        const std::filesystem::path built = folder.getPath() / ".vlxcache/scripts/Test" / platform::SharedLibrary::getFileName("game");
        const std::filesystem::path sdk = folder.getPath() / "sdk";
    };
} //namespace vlx::tests

#endif //VLX_TESTS_SCRIPTED_PROJECT_HPP

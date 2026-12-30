#include "project_scripts.hpp"
#include "scripted_project.hpp"
#include "wait_for.hpp"

#include "vellumix/core/path.hpp"

#include <doctest/doctest.h>

#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

namespace vlx::tests
{
    using State = editor::ProjectScripts::State;

    class BuildableProject : public ScriptedProject
    {
    public:
        BuildableProject()
        {
            std::filesystem::remove(built);
            folder.write("CMakeLists.txt", "");
            writeScript("first");

            folder.write("sdk/BuildScripts.cmake", std::format(R"(
                cmake_minimum_required(VERSION 3.29)
                file(APPEND "${{PROJECT}}/builds.txt" "x")
                file(READ "${{PROJECT}}/scripts/game.cpp" script)

                if(script STREQUAL "broken")
                    execute_process(COMMAND ${{CMAKE_COMMAND}} -E echo "${{PROJECT}}/scripts/game.cpp(3,1): error C2065: 'x': undeclared identifier")
                    cmake_language(EXIT 1)
                elseif(script STREQUAL "silent")
                    cmake_language(EXIT 1)
                endif()

                file(COPY_FILE "{}" "{}")
                file(APPEND "{}" "${{script}}")
            )", core::toUtf8(k_testGame.generic_u8string()), core::toUtf8(built.generic_u8string()), core::toUtf8(built.generic_u8string())));
        }

        void writeScript(std::string_view text) const
        {
            folder.write("scripts/game.cpp", text);
        }

        size_t countBuilds() const
        {
            std::ifstream file(folder.getPath() / "builds.txt");
            return static_cast<size_t>(std::distance(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()));
        }

        std::string findLoaded() const
        {
            std::string scripts;

            for(const auto& copy : std::filesystem::directory_iterator(project.getLibrariesDirectory() / "loaded"))
            {
                std::ifstream file(copy.path() / built.filename(), std::ios::binary);
                file.seekg(static_cast<std::streamoff>(std::filesystem::file_size(k_testGame)));
                scripts.append(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            }

            return scripts;
        }
    };

    static bool finish(editor::ProjectScripts& scripts)
    {
        return waitFor([&scripts]
        {
            scripts.update();
            return !scripts.isBuilding();
        });
    }

    TEST_CASE("Project scripts: they are built in the background and then loaded")
    {
        const BuildableProject buildable;
        engine::script::ScriptRegistry registry;
        engine::InputMap inputMap;
        editor::ProjectScripts scripts(registry, inputMap, buildable.project, buildable.sdk);

        CHECK(scripts.getState() == State::None);

        scripts.build();
        CHECK(scripts.getState() == State::Building);
        CHECK_FALSE(scripts.canPlay());
        CHECK_FALSE(registry.has("Rename"));

        REQUIRE(finish(scripts));
        CHECK(scripts.getState() == State::Ready);
        CHECK(scripts.canPlay());
        CHECK(registry.has("Rename"));
    }

    TEST_CASE("Project scripts: errors are told, and fixing them is enough to go on")
    {
        const BuildableProject buildable;
        engine::script::ScriptRegistry registry;
        engine::InputMap inputMap;
        editor::ProjectScripts scripts(registry, inputMap, buildable.project, buildable.sdk);

        buildable.writeScript("broken");
        scripts.build();
        REQUIRE(finish(scripts));

        CHECK(scripts.getState() == State::Failed);
        CHECK_FALSE(scripts.canPlay());
        CHECK_FALSE(registry.has("Rename"));
        REQUIRE(scripts.getErrors().size() == 1);
        CHECK(scripts.getErrors()[0] == editor::BuildError{"scripts/game.cpp", 3, "'x': undeclared identifier (C2065)"});

        buildable.writeScript("fixed");
        scripts.buildChanges();
        REQUIRE(finish(scripts));

        CHECK(scripts.getState() == State::Ready);
        CHECK(scripts.getErrors().empty());
        CHECK(registry.has("Rename"));
    }

    TEST_CASE("Project scripts: a build that fails without an error still says something")
    {
        const BuildableProject buildable;
        engine::script::ScriptRegistry registry;
        engine::InputMap inputMap;
        editor::ProjectScripts scripts(registry, inputMap, buildable.project, buildable.sdk);

        buildable.writeScript("silent");
        scripts.build();
        REQUIRE(finish(scripts));

        CHECK(scripts.getState() == State::Failed);
        CHECK(scripts.getErrors().size() == 1);
    }

    TEST_CASE("Project scripts: new scripts replace the loaded ones")
    {
        const BuildableProject buildable;
        engine::script::ScriptRegistry registry;
        engine::InputMap inputMap;
        editor::ProjectScripts scripts(registry, inputMap, buildable.project, buildable.sdk);

        scripts.build();
        REQUIRE(finish(scripts));
        CHECK(buildable.findLoaded() == "first");

        buildable.writeScript("second");
        scripts.buildChanges();
        REQUIRE(finish(scripts));

        CHECK(scripts.getState() == State::Ready);
        CHECK(buildable.findLoaded() == "second");
        CHECK(registry.has("Rename"));
        CHECK(registry.create("Rename") != nullptr);
        CHECK(inputMap.findButton("Jump").isValid());
    }

    TEST_CASE("Project scripts: a running game keeps its scripts until it is stopped")
    {
        const BuildableProject buildable;
        engine::script::ScriptRegistry registry;
        engine::InputMap inputMap;
        editor::ProjectScripts scripts(registry, inputMap, buildable.project, buildable.sdk);

        scripts.build();
        REQUIRE(finish(scripts));
        scripts.setPlaying(true);

        buildable.writeScript("second");
        scripts.buildChanges();
        REQUIRE(finish(scripts));
        scripts.update();

        CHECK(scripts.getState() == State::WaitsForStop);
        CHECK(buildable.findLoaded() == "first");
        CHECK(registry.has("Rename"));

        scripts.setPlaying(false);
        scripts.update();

        CHECK(scripts.getState() == State::Ready);
        CHECK(scripts.canPlay());
        CHECK(buildable.findLoaded() == "second");
        CHECK(registry.has("Rename"));
    }

    TEST_CASE("Project scripts: a build with errors leaves the loaded scripts alone")
    {
        const BuildableProject buildable;
        engine::script::ScriptRegistry registry;
        engine::InputMap inputMap;
        editor::ProjectScripts scripts(registry, inputMap, buildable.project, buildable.sdk);

        scripts.build();
        REQUIRE(finish(scripts));

        buildable.writeScript("broken");
        scripts.buildChanges();
        REQUIRE(finish(scripts));

        CHECK(scripts.getState() == State::Failed);
        CHECK_FALSE(scripts.canPlay());
        CHECK(buildable.findLoaded() == "first");
        CHECK(registry.has("Rename"));
    }

    TEST_CASE("Project scripts: only changed files start a new build")
    {
        const BuildableProject buildable;
        engine::script::ScriptRegistry registry;
        engine::InputMap inputMap;
        editor::ProjectScripts scripts(registry, inputMap, buildable.project, buildable.sdk);

        scripts.build();
        REQUIRE(finish(scripts));

        scripts.buildChanges();
        CHECK_FALSE(scripts.isBuilding());
        CHECK(buildable.countBuilds() == 1);

        SUBCASE("A new file") { buildable.folder.write("scripts/enemies/enemy.hpp", ""); }
        SUBCASE("A removed file") { std::filesystem::remove(buildable.folder.getPath() / "CMakeLists.txt"); }

        scripts.buildChanges();
        CHECK(scripts.isBuilding());
        REQUIRE(finish(scripts));
        CHECK(buildable.countBuilds() == 2);
    }

    TEST_CASE("Project scripts: a file saved during the build is built as well")
    {
        const BuildableProject buildable;
        engine::script::ScriptRegistry registry;
        engine::InputMap inputMap;
        editor::ProjectScripts scripts(registry, inputMap, buildable.project, buildable.sdk);

        buildable.writeScript("broken");
        scripts.build();
        buildable.writeScript("fixed");
        REQUIRE(finish(scripts));

        CHECK(scripts.getState() == State::Ready);
        CHECK(buildable.countBuilds() == 2);
    }

    TEST_CASE("Project scripts: a damaged sdk is told instead of starting a build")
    {
        const BuildableProject buildable;
        std::filesystem::remove_all(buildable.sdk);

        engine::script::ScriptRegistry registry;
        engine::InputMap inputMap;
        editor::ProjectScripts scripts(registry, inputMap, buildable.project, buildable.sdk);

        scripts.build();
        CHECK(scripts.getState() == State::Failed);
        CHECK(scripts.getErrors().size() == 1);
        CHECK(buildable.countBuilds() == 0);
    }

    TEST_CASE("Project scripts: a project without scripts builds nothing and can play")
    {
        const TestFolder folder;
        project::Project project;
        project.file = folder.getPath() / "test.vlxproject";

        engine::script::ScriptRegistry registry;
        engine::InputMap inputMap;
        editor::ProjectScripts scripts(registry, inputMap, project, folder.getPath() / "sdk");

        scripts.build();
        scripts.buildChanges();
        scripts.update();

        CHECK(scripts.getState() == State::None);
        CHECK(scripts.canPlay());
        CHECK(std::filesystem::is_empty(folder.getPath()));
    }
} //namespace vlx::tests

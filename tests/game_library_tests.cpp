#include "project_libraries.hpp"
#include "scripted_project.hpp"
#include "test_folder.hpp"
#include "test_input.hpp"

#include "engine/components/name.hpp"
#include "engine/components/scripts.hpp"
#include "engine/game_libraries.hpp"
#include "engine/scene.hpp"
#include "engine/simulation.hpp"

#include "vellumix/platform/process.hpp"
#include "vellumix/platform/shared_library.hpp"

#include <doctest/doctest.h>

#include <filesystem>
#include <set>
#include <string>
#include <string_view>

namespace vlx::tests
{
    using engine::GameLibraries;
    using engine::components::Name;
    using engine::components::Scripts;
    using platform::Key;
    using platform::SharedLibrary;

    class CountFire : public engine::script::Script
    {
    public:
        void onStart() override { m_fire = input().findButton("Fire"); }
        void onUpdate(float) override { entity().transform().position.x += input().wasPressed(m_fire) ? 1.0f : 0.0f; }

    private:
        engine::ButtonAction m_fire;
    };

    static engine::Entity addScripted(engine::Scene& scene, std::string_view script)
    {
        engine::Entity entity = scene.createEntity();
        entity.add<Name>({"Untouched"});
        entity.add<Scripts>({{std::string(script)}});
        return entity;
    }

    TEST_CASE("Game library: its scripts run, and unloading takes away only what came from it")
    {
        engine::script::ScriptRegistry scripts;
        engine::InputMap inputMap;
        GameLibraries libraries(scripts, inputMap);

        REQUIRE(libraries.load(k_testGame));
        scripts.add<CountFire>("CountFire");
        inputMap.addButton("Fire").bind(Key::F);

        CHECK(scripts.has("Rename"));
        CHECK(inputMap.findButton("Jump").isValid());

        {
            engine::Scene scene("Test");
            engine::Entity entity = addScripted(scene, "Rename");

            platform::TestInput input;
            engine::Simulation simulation;
            simulation.start(scene, scripts, inputMap);
            simulation.update(1.0f / 60.0f, input.get());
            simulation.stop();

            CHECK(entity.get<Name>()->value == "Renamed by the library");
        }

        libraries.unload();
        CHECK_FALSE(scripts.has("Rename"));
        CHECK_FALSE(inputMap.findButton("Jump").isValid());
        CHECK(scripts.has("CountFire"));

        engine::Scene scene("Test");
        engine::Entity entity = addScripted(scene, "CountFire");

        platform::TestInput input;
        engine::Simulation simulation;
        simulation.start(scene, scripts, inputMap);
        input.press(Key::F);
        simulation.update(1.0f / 60.0f, input.get());
        CHECK(entity.getTransform().position.x == 1.0f);

        REQUIRE(libraries.load(k_testGame));
        CHECK(scripts.has("Rename"));
    }

    TEST_CASE("Game library: a file that is no game library changes nothing")
    {
        const TestFolder folder;

        engine::script::ScriptRegistry scripts;
        engine::InputMap inputMap;
        GameLibraries libraries(scripts, inputMap);

        CHECK_FALSE(libraries.load(folder.getPath() / SharedLibrary::getFileName("missing")));
        CHECK_FALSE(libraries.load(folder.write(SharedLibrary::getFileName("text"), "This is a text")));
        CHECK_FALSE(libraries.load(platform::getExecutableDirectory() / SharedLibrary::getFileName("vellumix_physics")));
        CHECK(scripts.getNames().empty());
    }

    TEST_CASE("Game library: it tells for which engine it was built")
    {
        const TestFolder folder;
        const auto build = GameLibraries::readBuild(k_testGame);

        REQUIRE(build);
        CHECK(build->configuration == "Test");
        CHECK(build->headers == "test");

        CHECK_FALSE(GameLibraries::readBuild(folder.getPath() / "missing"));
        CHECK_FALSE(GameLibraries::readBuild(folder.write("empty", "")));
        CHECK_FALSE(GameLibraries::readBuild(folder.write("other", "Another file; with: signs")));
        CHECK_FALSE(GameLibraries::readBuild(folder.write("cut_off", "VellumixGameLibrary:Test")));
        CHECK_FALSE(GameLibraries::readBuild(folder.write("no_headers", "VellumixGameLibrary:Test;")));
    }

    TEST_CASE("Project libraries: scripts can be built again while they are loaded")
    {
        const ScriptedProject scripted;

        engine::script::ScriptRegistry scripts;
        engine::InputMap inputMap;
        editor::ProjectLibraries libraries(scripts, inputMap, scripted.sdk);

        REQUIRE(libraries.load(scripted.project));
        CHECK(scripts.has("Rename"));
        CHECK_NOTHROW(scripted.build());

        REQUIRE(libraries.load(scripted.project));
        CHECK(scripts.has("Rename"));

        libraries.unload();
        CHECK_FALSE(scripts.has("Rename"));
        CHECK_FALSE(scripted.hasCopies());
    }

    TEST_CASE("Project libraries: two editors can open the same project")
    {
        const ScriptedProject scripted;

        engine::script::ScriptRegistry firstScripts;
        engine::script::ScriptRegistry secondScripts;
        engine::InputMap firstInput;
        engine::InputMap secondInput;
        editor::ProjectLibraries first(firstScripts, firstInput, scripted.sdk);
        editor::ProjectLibraries second(secondScripts, secondInput, scripted.sdk);

        REQUIRE(first.load(scripted.project));
        REQUIRE(second.load(scripted.project));

        first.unload();
        CHECK(secondScripts.has("Rename"));
        CHECK(secondScripts.create("Rename") != nullptr);

        second.unload();
        CHECK_FALSE(scripted.hasCopies());
    }

    TEST_CASE("Project libraries: copies that a crashed editor left behind are removed")
    {
        const ScriptedProject scripted;
        const std::filesystem::path copies = ".vlxcache/scripts/loaded";
        scripted.folder.write(copies / "1" / SharedLibrary::getFileName("game"), "old");
        scripted.folder.write(copies / "7" / SharedLibrary::getFileName("game"), "old");

        engine::script::ScriptRegistry scripts;
        engine::InputMap inputMap;
        editor::ProjectLibraries libraries(scripts, inputMap, scripted.sdk);

        REQUIRE(libraries.load(scripted.project));
        CHECK(scripts.has("Rename"));

        libraries.unload();
        CHECK_FALSE(scripted.hasCopies());
    }

    TEST_CASE("Project libraries: scripts for another engine, missing scripts and a missing sdk are refused")
    {
        const ScriptedProject scripted;

        engine::script::ScriptRegistry scripts;
        engine::InputMap inputMap;
        editor::ProjectLibraries libraries(scripts, inputMap, scripted.sdk);

        SUBCASE("Another engine") { scripted.setEngine("changed"); }
        SUBCASE("Not built") { std::filesystem::remove(scripted.built); }
        SUBCASE("No sdk") { std::filesystem::remove_all(scripted.sdk); }
        SUBCASE("Not a library") { scripted.folder.write(scripted.built, "VellumixGameLibrary:Test:test;"); }

        CHECK_FALSE(libraries.load(scripted.project));
        CHECK(scripts.getNames().empty());
        CHECK_FALSE(scripted.hasCopies());
    }

    TEST_CASE("Project libraries: a finished game gets every library beside the scripts, but no debug files")
    {
        const ScriptedProject scripted;
        const std::filesystem::path folder = scripted.built.parent_path();
        const std::filesystem::path other = folder / SharedLibrary::getFileName("other");
        scripted.folder.write(folder / "game.pdb", "for the debugger");
        scripted.folder.write(other, "a library that the scripts use");

        const editor::ProjectLibraries::Built built = editor::ProjectLibraries::findBuilt(scripted.project, scripted.sdk);

        CHECK(built.problem == "");
        CHECK(built.folder == folder);
        CHECK(std::set(built.files.begin(), built.files.end()) == std::set{scripted.built, other});
    }

    TEST_CASE("Project libraries: the reason why scripts are not ready is told")
    {
        ScriptedProject scripted;
        const std::string file = SharedLibrary::getFileName("game").string();
        std::string problem;

        SUBCASE("Another engine")
        {
            scripted.setEngine("changed");
            problem = file + " was built for another version of the engine. Build the scripts again.";
        }

        SUBCASE("Not built")
        {
            std::filesystem::remove(scripted.built);
            problem = file + " is missing. Build the scripts for the Test editor first.";
        }

        SUBCASE("No sdk")
        {
            std::filesystem::remove_all(scripted.sdk);
            problem = "The folder \"sdk\" beside the editor is missing or damaged.";
        }

        SUBCASE("No scripts")
        {
            scripted.project.libraries.clear();
        }

        const editor::ProjectLibraries::Built built = editor::ProjectLibraries::findBuilt(scripted.project, scripted.sdk);

        CHECK(built.problem == problem);
        CHECK(built.files.empty());
    }

    TEST_CASE("Project libraries: a project without scripts needs neither sdk nor library")
    {
        const TestFolder folder;
        project::Project project;
        project.file = folder.getPath() / "test.vlxproject";

        engine::script::ScriptRegistry scripts;
        engine::InputMap inputMap;
        editor::ProjectLibraries libraries(scripts, inputMap, folder.getPath() / "sdk");

        CHECK(libraries.load(project));
        CHECK(std::filesystem::is_empty(folder.getPath()));
    }
} //namespace vlx::tests

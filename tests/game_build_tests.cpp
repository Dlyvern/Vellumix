#include "game_build.hpp"
#include "test_folder.hpp"

#include "vellumix/core/path.hpp"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace vlx::tests
{
    static std::string readText(const std::filesystem::path& file)
    {
        std::ifstream stream(file, std::ios::binary);
        return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    }

    static editor::GameProgram writePrograms(const TestFolder& folder)
    {
        folder.write("bin/shaders/tonemap.frag.spv", "shader");
        folder.write("bin/fonts/Roboto-Medium.ttf", "font");
        folder.write("bin/game_files/licenses.txt", "licenses");
        folder.write("bin/game_files/msvcp140.dll", "library");
        folder.write("bin/nvngx_dlss.dll", "not for games");
        folder.write("bin/vellumix_core.dll", "core");
        folder.write("bin/vellumix_engine.dll", "engine");
        folder.write("bin/vellumix_editor.exe", "editor");
        return {folder.write("bin/vellumix_game.exe", "game"), {"vellumix_core.dll", "vellumix_engine.dll"}};
    }

    TEST_CASE("Build Game: the folder gets the program with the name of the game and everything it needs")
    {
        const TestFolder folder;
        const editor::GameProgram program = writePrograms(folder);
        const std::filesystem::path target = folder.getPath() / "Project" / "Builds" / "Windows";

        const editor::GameBuild build = editor::buildGame(program, "My Game", target);

        CHECK(build.error == "");
        CHECK(build.program == target / "My Game.exe");
        CHECK(readText(target / "My Game.exe") == "game");
        CHECK(readText(target / "vellumix_core.dll") == "core");
        CHECK(readText(target / "vellumix_engine.dll") == "engine");
        CHECK(readText(target / "shaders" / "tonemap.frag.spv") == "shader");
        CHECK(readText(target / "fonts" / "Roboto-Medium.ttf") == "font");
        CHECK(readText(target / "licenses.txt") == "licenses");
        CHECK(readText(target / "msvcp140.dll") == "library");
        CHECK(!std::filesystem::exists(target / "game_files"));
        CHECK(!std::filesystem::exists(target / "nvngx_dlss.dll"));
        CHECK(!std::filesystem::exists(target / "vellumix_editor.exe"));
    }

    TEST_CASE("Build Game: the scripts of the project lie beside the program and never replace the engine")
    {
        const TestFolder folder;
        editor::GameProgram program = writePrograms(folder);
        program.scripts = {folder.write("scripts/game.dll", "scripts"), folder.write("scripts/vellumix_engine.dll", "not the engine")};
        const std::filesystem::path target = folder.getPath() / "Windows";

        CHECK(editor::buildGame(program, "Game", target).error == "");
        CHECK(readText(target / "game.dll") == "scripts");
        CHECK(readText(target / "Game.exe") == "game");
        CHECK(readText(target / "vellumix_engine.dll") == "engine");

        std::filesystem::remove(program.scripts.front());
        CHECK(editor::buildGame(program, "Game", target).error == "game.dll could not be copied. The log says why.");
    }

    TEST_CASE("Build Game: building again replaces its own files and keeps all others")
    {
        const TestFolder folder;
        const editor::GameProgram program = writePrograms(folder);
        const std::filesystem::path target = folder.getPath() / "Windows";
        REQUIRE(editor::buildGame(program, "Game", target).error == "");

        folder.write("Windows/notes.txt", "mine");
        folder.write("Windows/shaders/own.txt", "mine too");
        folder.write("bin/vellumix_game.exe", "new game");
        folder.write("bin/vellumix_engine.dll", "new engine");
        folder.write("bin/shaders/tonemap.frag.spv", "new shader");

        CHECK(editor::buildGame(program, "Game", target).error == "");
        CHECK(readText(target / "Game.exe") == "new game");
        CHECK(readText(target / "vellumix_engine.dll") == "new engine");
        CHECK(readText(target / "shaders" / "tonemap.frag.spv") == "new shader");
        CHECK(readText(target / "notes.txt") == "mine");
        CHECK(readText(target / "shaders" / "own.txt") == "mine too");
    }

    TEST_CASE("Build Game: names that Windows does not allow become allowed ones")
    {
        const TestFolder folder;
        const editor::GameProgram program = writePrograms(folder);
        const std::filesystem::path target = folder.getPath() / "Windows";

        CHECK(editor::buildGame(program, "What? 1/2", target).program == target / "What_ 1_2.exe");
        CHECK(editor::buildGame(program, "Version 1.5", target).program == target / "Version 1.5.exe");

        const std::filesystem::path foreign = u8"\u00FC \u041F \u65E5";
        const std::filesystem::path foreignProgram = target / u8"\u00FC \u041F \u65E5.exe";
        CHECK(core::toUtf8(editor::buildGame(program, core::toUtf8(foreign), target).program) == core::toUtf8(foreignProgram));
        CHECK(std::filesystem::exists(foreignProgram));
    }

    TEST_CASE("Build Game: a problem is told and leaves no half game behind")
    {
        const TestFolder folder;
        const std::filesystem::path target = folder.getPath() / "Windows";

        const editor::GameBuild missing = editor::buildGame({folder.getPath() / "bin" / "vellumix_game.exe", {}}, "Game", target);
        CHECK(missing.program.empty());
        CHECK(missing.error == "vellumix_game.exe is missing beside the editor.");
        CHECK(!std::filesystem::exists(target));

        const editor::GameProgram program = writePrograms(folder);
        CHECK(editor::buildGame(program, " ", target).error == "The project needs a name first.");
        CHECK(!std::filesystem::exists(target));

        std::filesystem::create_directories(target / "Game.exe");
        const editor::GameBuild blocked = editor::buildGame(program, "Game", target);
        CHECK(blocked.program.empty());
        CHECK(blocked.error == "Game.exe could not be written. Close the game if it is still running.");
        CHECK(!std::filesystem::exists(target / "shaders"));

        std::filesystem::remove_all(folder.getPath() / "bin" / "game_files");
        const editor::GameBuild incomplete = editor::buildGame(program, "Other", target);
        CHECK(incomplete.program.empty());
        CHECK(incomplete.error == "The folder \"game_files\" could not be copied. The log says why.");

        std::filesystem::remove(folder.getPath() / "bin" / "vellumix_engine.dll");
        const editor::GameBuild withoutEngine = editor::buildGame(program, "Other", target);
        CHECK(withoutEngine.program.empty());
        CHECK(withoutEngine.error == "vellumix_engine.dll could not be copied. The log says why.");
    }

    TEST_CASE("Build Game: the check before a build tells problems early and changes no older build")
    {
        const TestFolder folder;
        const editor::GameProgram program = writePrograms(folder);
        const std::filesystem::path target = folder.getPath() / "Windows";

        CHECK(editor::prepareGame(program, " ", target).error == "The project needs a name first.");
        CHECK(editor::prepareGame({folder.getPath() / "nothing.exe", {}}, "Game", target).error == "nothing.exe is missing beside the editor.");
        CHECK(!std::filesystem::exists(target));

        CHECK(editor::prepareGame(program, "Game", target).program == target / "Game.exe");
        CHECK(std::filesystem::is_directory(target));
        CHECK(!std::filesystem::exists(target / "Game.exe"));

        folder.write("Windows/Game.exe", "old game");
        CHECK(editor::prepareGame(program, "Game", target).error == "");
        CHECK(readText(target / "Game.exe") == "old game");

        std::filesystem::create_directories(target / "Blocked.exe");
        CHECK(editor::prepareGame(program, "Blocked", target).error == "Blocked.exe could not be written. Close the game if it is still running.");
    }
} //namespace vlx::tests

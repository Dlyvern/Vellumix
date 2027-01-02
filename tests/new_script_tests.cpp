#include "build_source.hpp"
#include "game_source.hpp"
#include "new_script.hpp"
#include "test_folder.hpp"

#include "vellumix/project/project.hpp"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

namespace vlx::tests
{
    using State = editor::NewScript::State;

    class EmptyProject
    {
    public:
        EmptyProject()
        {
            project.name = "Test";
            project.engineVersion = "test";
            project.file = folder.getPath() / "test.vlxproject";
            REQUIRE(project::saveProject(project));
        }

        std::string read(const std::filesystem::path& name) const
        {
            std::ifstream stream(folder.getPath() / name, std::ios::binary);
            return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
        }

        State check(std::string_view name)
        {
            return editor::NewScript(name, project).getState();
        }

        std::optional<editor::NewScript::Created> create(std::string_view name)
        {
            return editor::NewScript(name, project).create();
        }

        const TestFolder folder;
        project::Project project;
    };

    static std::string addTo(std::string text, std::string_view script, std::string_view header)
    {
        editor::GameSource source(std::move(text));
        REQUIRE(source.addScript(script, header));
        CHECK(source.hasScript(script));
        return source.getText();
    }

    TEST_CASE("Game source: a script goes behind the last one and its include into the right place")
    {
        const std::string text = R"(#include "mover.hpp"
#include "spinner.hpp"

#include "engine/game.hpp"

void registerGame(vlx::engine::Game& game)
{
    game.scripts.add<Mover>("Mover");
    game.scripts.add<Spinner>("Spinner");

    auto jump = game.input.addButton("Jump");
}
)";

        CHECK(addTo(text, "Door", "door.hpp") == R"(#include "door.hpp"
#include "mover.hpp"
#include "spinner.hpp"

#include "engine/game.hpp"

void registerGame(vlx::engine::Game& game)
{
    game.scripts.add<Mover>("Mover");
    game.scripts.add<Spinner>("Spinner");
    game.scripts.add<Door>("Door");

    auto jump = game.input.addButton("Jump");
}
)");

        CHECK(addTo(text, "Quest", "quest.hpp").starts_with("#include \"mover.hpp\"\n#include \"quest.hpp\"\n#include \"spinner.hpp\"\n\n#include \"engine/game.hpp\""));
        CHECK(addTo(text, "Torch", "torch.hpp").starts_with("#include \"mover.hpp\"\n#include \"spinner.hpp\"\n#include \"torch.hpp\"\n\n#include \"engine/game.hpp\""));
    }

    TEST_CASE("Game source: the first script starts its own block")
    {
        const std::string head = "#include \"engine/game.hpp\"\n\nvoid registerGame(vlx::engine::Game& game)\n{\n";
        const std::string added = "#include \"door.hpp\"\n\n" + head + "    game.scripts.add<Door>(\"Door\");\n";

        CHECK(addTo(head + "}\n", "Door", "door.hpp") == added + "}\n");
        CHECK(addTo(head + "\n}\n", "Door", "door.hpp") == added + "\n}\n");
        CHECK(addTo(head + "    game.input.addButton(\"Jump\");\n}\n", "Door", "door.hpp") == added + "\n    game.input.addButton(\"Jump\");\n}\n");
    }

    TEST_CASE("Game source: own names, tabs and line ends stay as they are")
    {
        const std::string text = "#include \"engine/game.hpp\"\r\n\r\nusing namespace vlx::engine;\r\n\r\nvoid registerGame(Game& g) {\r\n\tg.scripts.add<Mover>(\"Mover\"); // the player\r\n}\r\n";
        const std::string added = addTo(text, "Door", "door.hpp");

        CHECK(added.starts_with("#include \"door.hpp\"\r\n\r\n#include \"engine/game.hpp\"\r\n"));
        CHECK(added.ends_with("// the player\r\n\tg.scripts.add<Door>(\"Door\");\r\n}\r\n"));
    }

    TEST_CASE("Game source: comments are no code")
    {
        const std::string text = R"(/*
#include "old.hpp"
*/
#include "engine/game.hpp"

void registerGame(vlx::engine::Game& game)
{
    game.scripts.add<Mover>("http://mover");
    // game.scripts.add<Spinner>("Spinner");
    /*
    game.scripts.add<Door>("Door");
    */
}
)";

        CHECK_FALSE(editor::GameSource(text).hasScript("Spinner"));
        CHECK_FALSE(editor::GameSource(text).hasScript("Door"));

        const std::string added = addTo(text, "Door", "door.hpp");
        CHECK(added.find("*/\n#include \"door.hpp\"\n\n#include \"engine/game.hpp\"") != std::string::npos);
        CHECK(added.find("(\"http://mover\");\n    game.scripts.add<Door>(\"Door\");\n    // game") != std::string::npos);
    }

    TEST_CASE("Game source: a file without a clear place is left alone")
    {
        std::string text;

        SUBCASE("Empty") { text = ""; }
        SUBCASE("No function") { text = "#include \"engine/game.hpp\"\n"; }
        SUBCASE("No include") { text = "void registerGame(vlx::engine::Game& game)\n{\n}\n"; }
        SUBCASE("All in one line") { text = "#include \"engine/game.hpp\"\nvoid registerGame(vlx::engine::Game& game) {}\n"; }
        SUBCASE("Only announced") { text = "#include \"engine/game.hpp\"\nvoid registerGame(vlx::engine::Game& game);\n"; }

        editor::GameSource source(text);
        CHECK_FALSE(source.addScript("Door", "door.hpp"));
        CHECK(source.getText() == text);
    }

    TEST_CASE("Build source: a list that names every script finds them by itself from now on")
    {
        editor::BuildSource source(R"(cmake_minimum_required(VERSION 3.25)
project(Game LANGUAGES CXX) # vlx_add_game_library(old scripts/old.cpp)

vlx_add_game_library(game
    scripts/game.cpp
    scripts/enemies/wolf.cpp
)
)");

        REQUIRE(source.addScript("scripts/door.cpp", {"scripts/door.cpp", "scripts/enemies/wolf.cpp", "scripts/game.cpp"}));
        CHECK(source.getText() == R"(cmake_minimum_required(VERSION 3.25)
project(Game LANGUAGES CXX) # vlx_add_game_library(old scripts/old.cpp)

file(GLOB_RECURSE sources CONFIGURE_DEPENDS scripts/*.cpp)
vlx_add_game_library(game ${sources})
)");

        const std::string changed = source.getText();
        CHECK(source.addScript("scripts/lamp.cpp", {"scripts/door.cpp", "scripts/enemies/wolf.cpp", "scripts/game.cpp", "scripts/lamp.cpp"}));
        CHECK(source.getText() == changed);
    }

    TEST_CASE("Build source: line ends and the place in the line stay as they are")
    {
        editor::BuildSource source("if(WIN32)\r\n\tvlx_add_game_library(game scripts/game.cpp)\r\nendif()\r\n");

        REQUIRE(source.addScript("scripts/door.cpp", {"scripts/game.cpp", "scripts/door.cpp"}));
        CHECK(source.getText() == "if(WIN32)\r\n\tfile(GLOB_RECURSE sources CONFIGURE_DEPENDS scripts/*.cpp)\r\n\tvlx_add_game_library(game ${sources})\r\nendif()\r\n");
    }

    TEST_CASE("Build source: a list without a clear meaning is left alone")
    {
        std::string text;

        SUBCASE("Empty") { text = ""; }
        SUBCASE("A script was left out") { text = "vlx_add_game_library(game scripts/game.cpp)\n"; }
        SUBCASE("A file from somewhere else") { text = "vlx_add_game_library(game scripts/game.cpp scripts/old.cpp shared/math.cpp)\n"; }
        SUBCASE("Own variable") { text = "vlx_add_game_library(game ${files})\n"; }
        SUBCASE("Used name") { text = "set(sources a.cpp)\nvlx_add_game_library(game scripts/game.cpp scripts/old.cpp)\n"; }
        SUBCASE("Comment in the list") { text = "vlx_add_game_library(game\n    scripts/game.cpp # the start\n    scripts/old.cpp\n)\n"; }
        SUBCASE("Two libraries") { text = "vlx_add_game_library(game scripts/game.cpp)\nvlx_add_game_library(tools scripts/old.cpp)\n"; }
        SUBCASE("Search in a comment") { text = "# file(GLOB_RECURSE sources CONFIGURE_DEPENDS scripts/*.cpp)\n"; }
        SUBCASE("Search that misses new files") { text = "file(GLOB files scripts/*.cpp)\nvlx_add_game_library(game ${files})\n"; }

        editor::BuildSource source(text);
        CHECK_FALSE(source.addScript("scripts/door.cpp", {"scripts/door.cpp", "scripts/game.cpp", "scripts/old.cpp"}));
        CHECK(source.getText() == text);
    }

    TEST_CASE("New script: the name decides about the files and is checked")
    {
        EmptyProject empty;

        CHECK(editor::NewScript("Door", empty.project).getHeader() == "door.hpp");
        CHECK(editor::NewScript("Door", empty.project).getSource() == "door.cpp");
        CHECK(editor::NewScript(" DoorOpener ", empty.project).getHeader() == "door_opener.hpp");
        CHECK(editor::NewScript("NPCWalker2", empty.project).getHeader() == "npc_walker2.hpp");
        CHECK(editor::NewScript("Door_Opener", empty.project).getHeader() == "door_opener.hpp");

        CHECK(empty.check("Door") == State::Ready);
        CHECK(empty.check("  ") == State::NoName);

        for(const std::string_view name : {"2Doors", "_Door", "Door Opener", "Door-Opener", "../Door", "T\xC3\xBCr", "class", "vlx", "Con", "Lpt1"})
        {
            CAPTURE(name);
            CHECK(empty.check(name) == State::BadName);
            CHECK_FALSE(empty.create(name));
        }

        CHECK(empty.check("Game") == State::Taken);
        CHECK_FALSE(empty.create("Game"));

        CHECK_FALSE(std::filesystem::exists(empty.folder.getPath() / "scripts"));
    }

    TEST_CASE("New script: the first one makes everything a project needs for scripts")
    {
        EmptyProject empty;
        const auto created = empty.create("DoorOpener");

        REQUIRE(created);
        CHECK(created->name == "DoorOpener");
        CHECK(created->file == empty.folder.getPath() / "scripts" / "door_opener.cpp");
        CHECK(created->missingInGame.empty());
        CHECK(created->missingInBuild.empty());

        CHECK(empty.read("scripts/door_opener.hpp").find("class DoorOpener : public vlx::engine::script::Script\n{\npublic:\n    void onStart() override;\n    void onUpdate(float deltaTime) override;\n};\n") != std::string::npos);
        CHECK(empty.read("scripts/door_opener.hpp").starts_with("#ifndef DOOR_OPENER_HPP\n#define DOOR_OPENER_HPP\n"));
        CHECK(empty.read("scripts/door_opener.cpp") == "#include \"door_opener.hpp\"\n\nvoid DoorOpener::onStart()\n{\n\n}\n\nvoid DoorOpener::onUpdate(float deltaTime)\n{\n\n}\n");
        CHECK(empty.read("scripts/game.cpp").find("    game.scripts.add<DoorOpener>(\"DoorOpener\");\n}") != std::string::npos);
        CHECK(empty.read("CMakeLists.txt").ends_with("\n\nfile(GLOB_RECURSE sources CONFIGURE_DEPENDS scripts/*.cpp)\nvlx_add_game_library(game ${sources})\n"));

        project::Project saved;
        REQUIRE(project::loadProject(empty.project.file, saved));
        CHECK(empty.project.libraries == std::vector<std::string>{"game"});
        CHECK(saved.libraries == empty.project.libraries);
    }

    TEST_CASE("New script: the next one only adds itself")
    {
        EmptyProject empty;
        REQUIRE(empty.create("Door"));
        const std::string build = empty.read("CMakeLists.txt");

        CHECK(empty.check("Door") == State::Taken);
        CHECK_FALSE(empty.create("Door"));

        const auto lamp = empty.create("Lamp");
        REQUIRE(lamp);
        CHECK(lamp->missingInBuild.empty());
        CHECK(empty.read("CMakeLists.txt") == build);
        CHECK(empty.read("scripts/game.cpp").find("add<Door>(\"Door\");\n    game.scripts.add<Lamp>(\"Lamp\");\n}") != std::string::npos);
        CHECK(empty.project.libraries.size() == 1);
    }

    TEST_CASE("New script: a project with the old list and scripts without a source file goes on working")
    {
        EmptyProject empty;
        empty.project.libraries = {"game"};
        empty.folder.write("CMakeLists.txt", "vlx_add_game_library(game\n    scripts/game.cpp\n)\n");
        empty.folder.write("scripts/mover.hpp", "class Mover {};\n");
        empty.folder.write("scripts/game.cpp", "#include \"mover.hpp\"\n\n#include \"engine/game.hpp\"\n\nvoid registerGame(vlx::engine::Game& game)\n{\n    game.scripts.add<Mover>(\"Mover\");\n}\n");

        const auto created = empty.create("Door");

        REQUIRE(created);
        CHECK(created->missingInGame.empty());
        CHECK(created->missingInBuild.empty());
        CHECK(empty.check("Mover") == State::Taken);
        CHECK(empty.read("scripts/mover.hpp").starts_with("class Mover {};"));
        CHECK(empty.read("CMakeLists.txt").find("file(GLOB_RECURSE sources CONFIGURE_DEPENDS scripts/*.cpp)") != std::string::npos);
        CHECK(empty.read("CMakeLists.txt").find("scripts/game.cpp") == std::string::npos);
    }

    TEST_CASE("New script: a source file without a header is taken too")
    {
        EmptyProject empty;
        empty.folder.write("scripts/door.cpp", "own code");

        CHECK(empty.check("Door") == State::Taken);
        CHECK_FALSE(empty.create("Door"));
        CHECK(empty.read("scripts/door.cpp") == "own code");
    }

    TEST_CASE("New script: a script in another file is taken too")
    {
        EmptyProject empty;
        REQUIRE(empty.create("Door"));
        std::filesystem::rename(empty.folder.getPath() / "scripts/door.hpp", empty.folder.getPath() / "scripts/doors.hpp");

        CHECK(empty.check("Door") == State::Taken);
    }

    TEST_CASE("New script: own files are never replaced, missing lines are told")
    {
        EmptyProject empty;
        empty.folder.write("scripts/game.cpp", "own code");
        empty.folder.write("CMakeLists.txt", "own build");
        const auto created = empty.create("Door");

        REQUIRE(created);
        CHECK(created->missingInGame == "#include \"door.hpp\"\ngame.scripts.add<Door>(\"Door\");");
        CHECK(created->missingInBuild == "scripts/door.cpp");
        CHECK(empty.read("scripts/game.cpp") == "own code");
        CHECK(empty.read("CMakeLists.txt") == "own build");
        CHECK(std::filesystem::exists(created->file));
        CHECK(empty.project.libraries.size() == 1);
    }

    TEST_CASE("New script: nothing stays behind when the project can not be saved")
    {
        EmptyProject empty;
        empty.folder.write("test.vlxproject", "damaged");

        CHECK_FALSE(empty.create("Door"));
        CHECK(empty.project.libraries.empty());
        CHECK_FALSE(std::filesystem::exists(empty.folder.getPath() / "scripts"));
        CHECK_FALSE(std::filesystem::exists(empty.folder.getPath() / "CMakeLists.txt"));
    }
} //namespace vlx::tests

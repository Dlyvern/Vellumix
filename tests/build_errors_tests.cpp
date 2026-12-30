#include "build_errors.hpp"

#include <doctest/doctest.h>

#include <vector>

namespace vlx::tests
{
    using editor::BuildError;
    using editor::readBuildErrors;

    TEST_CASE("Build errors: a compiler error of Visual Studio names file, line and reason")
    {
        const std::vector<BuildError> errors = readBuildErrors(
            "MSBuild version 18.10.1 for .NET Framework\r\n"
            "  game.cpp\r\n"
            "C:\\My Größe 測試\\scripts\\mover.hpp(15,9): error C2065: 'm_mov': undeclared identifier [C:\\My Größe 測試\\build\\game.vcxproj]\r\n"
            "  (compiling source file '../scripts/game.cpp')\r\n"
            "  \r\n"
            "C:\\My Größe 測試\\scripts\\game.cpp(33,10): error C1083: Cannot open include file: 'nothere.hpp': No such file or directory [C:\\My Größe 測試\\build\\game.vcxproj]\r\n");

        REQUIRE(errors.size() == 2);
        CHECK(errors[0].file == "C:\\My Größe 測試\\scripts\\mover.hpp");
        CHECK(errors[0].line == 15);
        CHECK(errors[0].text == "'m_mov': undeclared identifier (C2065)");
        CHECK(errors[0].getPlace() == "C:\\My Größe 測試\\scripts\\mover.hpp:15");
        CHECK(errors[1].line == 33);
        CHECK(errors[1].text == "Cannot open include file: 'nothere.hpp': No such file or directory (C1083)");
    }

    TEST_CASE("Build errors: the notes that explain an error are not errors of their own")
    {
        const std::vector<BuildError> errors = readBuildErrors(
            "C:\\game\\scripts\\mover.hpp(50,53): error C2661: 'asin': no overloaded function takes 2 arguments [C:\\game\\build\\game.vcxproj]\n"
            "  (compiling source file '../../../../scripts/game.cpp')\n"
            "      C:\\VC\\include\\cmath(844,1):\n"
            "      could be 'double asin(_Ty) noexcept'\n"
            "          C:\\game\\scripts\\mover.hpp(50,53):\n"
            "          'double asin(_Ty) noexcept': expects 1 arguments - 2 provided\n");

        REQUIRE(errors.size() == 1);
        CHECK(errors[0].line == 50);
    }

    TEST_CASE("Build errors: a linker error has no line")
    {
        const std::vector<BuildError> errors = readBuildErrors(
            "     Creating library C:/game/Release/game.lib and object C:/game/Release/game.exp\n"
            "game.obj : error LNK2019: unresolved external symbol \"void __cdecl missing(void)\" (?missing@@YAXXZ) referenced in function useIt [C:\\game\\game.vcxproj]\n"
            "C:\\game\\Release\\game.dll : fatal error LNK1120: 1 unresolved externals [C:\\game\\game.vcxproj]\n");

        REQUIRE(errors.size() == 2);
        CHECK(errors[0] == BuildError{"", 0, "unresolved external symbol \"void __cdecl missing(void)\" (?missing@@YAXXZ) referenced in function useIt (LNK2019)"});
        CHECK(errors[1] == BuildError{"", 0, "1 unresolved externals (LNK1120)"});
    }

    TEST_CASE("Build errors: CMake names its reason in the lines below")
    {
        const std::vector<BuildError> errors = readBuildErrors(
            "-- Selecting Windows SDK version 10.0.26100.0\n"
            "CMake Error at CMakeLists.txt:6 (vlx_add_game_libary):\n"
            "  Unknown CMake command \"vlx_add_game_libary\".\n"
            "\n"
            "\n"
            "-- Configuring incomplete, errors occurred!\n");

        REQUIRE(errors.size() == 1);
        CHECK(errors[0] == BuildError{"CMakeLists.txt", 6, "Unknown CMake command \"vlx_add_game_libary\"."});
    }

    TEST_CASE("Build errors: an error inside the engine's CMake files points to the project's own line")
    {
        const std::vector<BuildError> errors = readBuildErrors(
            "CMake Error at C:/engine/sdk/VellumixConfig.cmake:12 (add_library):\n"
            "  Cannot find source file:\n"
            "\n"
            "    scripts/gam.cpp\n"
            "\n"
            "Call Stack (most recent call first):\n"
            "  CMakeLists.txt:6 (vlx_add_game_library)\n"
            "\n"
            "CMake Generate step failed.  Build files cannot be regenerated correctly.\n");

        REQUIRE(errors.size() == 1);
        CHECK(errors[0] == BuildError{"CMakeLists.txt", 6, "Cannot find source file: scripts/gam.cpp"});
    }

    TEST_CASE("Build errors: a CMake error without a place is told too")
    {
        const std::vector<BuildError> errors = readBuildErrors("CMake Error: The source directory \"C:/game\" does not appear to contain CMakeLists.txt.\nSpecify --help for usage.\n");

        REQUIRE(errors.size() == 1);
        CHECK(errors[0] == BuildError{"", 0, "The source directory \"C:/game\" does not appear to contain CMakeLists.txt."});
    }

    TEST_CASE("Build errors: errors of GCC and Clang are read too")
    {
        const std::vector<BuildError> errors = readBuildErrors(
            "/home/me/game/scripts/mover.hpp: In member function 'virtual void Mover::onStart()':\n"
            "/home/me/game/scripts/mover.hpp:15:9: error: 'm_mov' was not declared in this scope; did you mean 'm_move'?\n"
            "   15 |         m_mov = input().findAxis2D(\"Move\");\n"
            "/home/me/game/scripts/game.cpp:33:10: fatal error: nothere.hpp: No such file or directory\n"
            "collect2: error: ld returned 1 exit status\n");

        REQUIRE(errors.size() == 3);
        CHECK(errors[0] == BuildError{"/home/me/game/scripts/mover.hpp", 15, "'m_mov' was not declared in this scope; did you mean 'm_move'?"});
        CHECK(errors[1] == BuildError{"/home/me/game/scripts/game.cpp", 33, "nothere.hpp: No such file or directory"});
        CHECK(errors[2] == BuildError{"", 0, "ld returned 1 exit status"});
    }

    TEST_CASE("Build errors: the same error from two source files is told once")
    {
        const std::vector<BuildError> errors = readBuildErrors(
            "C:\\game\\mover.hpp(15,9): error C2065: 'm_mov': undeclared identifier [C:\\game\\game.vcxproj]\n"
            "  (compiling source file '../first.cpp')\n"
            "C:\\game\\mover.hpp(15,9): error C2065: 'm_mov': undeclared identifier [C:\\game\\game.vcxproj]\n"
            "  (compiling source file '../second.cpp')\n");

        CHECK(errors.size() == 1);
    }

    TEST_CASE("Build errors: a good build and an empty output have none")
    {
        CHECK(readBuildErrors("").empty());
        CHECK(readBuildErrors("MSBuild version 18.10.1\n  error_screen.cpp\n  game.vcxproj -> C:\\game\\game.dll\n").empty());
        CHECK(readBuildErrors("C:\\game\\mover.hpp(3,1): warning C4100: 'x': unreferenced parameter [C:\\game\\game.vcxproj]").empty());
    }
} //namespace vlx::tests

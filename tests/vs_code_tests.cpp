#include "test_folder.hpp"
#include "vs_code.hpp"

#include "vellumix/core/path.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace vlx::tests
{
    using editor::VsCode;

    static std::filesystem::path makeSdk(const std::filesystem::path& place)
    {
        const std::filesystem::path sdk = place / "sdk";
        std::filesystem::create_directories(sdk);
        std::filesystem::copy(VLX_TESTS_VS_CODE_FILES, sdk / "vscode");
        return sdk;
    }

    static std::string readText(const std::filesystem::path& file)
    {
        std::ifstream stream(file, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(stream), {});
    }

    static std::string toSlashes(const std::filesystem::path& path)
    {
        const std::u8string text = path.generic_u8string();
        return {text.begin(), text.end()};
    }

    TEST_CASE("VS Code: the project folder comes first, then the file with its line")
    {
        const std::filesystem::path project = std::filesystem::path("C:/My games") / core::fromUtf8("Gr\xC3\xBCn");
        const std::filesystem::path file = project / "scripts/player.cpp";
        const std::string folder = core::toUtf8(std::filesystem::path(project).make_preferred());
        const std::string script = core::toUtf8(std::filesystem::path(file).make_preferred());

        CHECK(VsCode::makeArguments(project, {}, 0) == std::vector<std::string>{folder});
        CHECK(VsCode::makeArguments(project, file, 0) == std::vector<std::string>{folder, "--goto", script});
        CHECK(VsCode::makeArguments(project, file, 12) == std::vector<std::string>{folder, "--goto", script + ":12"});
    }

    TEST_CASE("VS Code: a project gets files that know the headers of the engine and keep CMake Tools quiet")
    {
        const TestFolder folder;
        const std::filesystem::path project = folder.getPath() / core::fromUtf8("Gr\xC3\xBCn game");
        const std::filesystem::path sdk = makeSdk(folder.getPath() / core::fromUtf8("\xC3\x84ngine $1 bin"));
        std::filesystem::create_directories(project);

        VsCode({}, sdk).setUp(project);

        const nlohmann::json properties = nlohmann::json::parse(readText(project / ".vscode/c_cpp_properties.json"));
        const nlohmann::json& configuration = properties.at("configurations").at(0);
        CHECK(properties.at("version") == 4);
        CHECK(configuration.at("includePath") == nlohmann::json{toSlashes(sdk / "include")});
        CHECK(configuration.at("defines") == nlohmann::json{"TEST_DEFINITION"});
        CHECK(configuration.at("cppStandard") == "c++20");
        CHECK(configuration.at("browse").at("path") == nlohmann::json{"${workspaceFolder}/scripts"});

        const nlohmann::json settings = nlohmann::json::parse(readText(project / ".vscode/settings.json"));
        CHECK(settings.at("cmake.configureOnOpen") == false);
        CHECK(settings.at("cmake.configureOnEdit") == false);
    }

    TEST_CASE("VS Code: files that are already there stay, only the place of the engine is brought up to date")
    {
        const TestFolder folder;
        const std::filesystem::path first = makeSdk(folder.getPath() / "first");
        const std::filesystem::path second = makeSdk(folder.getPath() / "second");
        const std::filesystem::path project = folder.getPath() / "game";
        const std::filesystem::path properties = folder.write("game/.vscode/c_cpp_properties.json", "");
        const std::filesystem::path settings = folder.write("game/.vscode/settings.json", "{\n    \"editor.fontSize\": 20\n}\n");

        SUBCASE("Own lines around ours")
        {
            std::filesystem::remove(properties);
            VsCode({}, first).setUp(project);

            std::string text = readText(properties);
            text.insert(text.find("\"defines\""), "// my note\n            \"compilerPath\": \"C:/tools/cl.exe\",\n            ");
            text.insert(text.find("\n            ],"), ",\n                \"C:/steamworks/sdk/include\"");
            std::ofstream(properties, std::ios::binary) << text;

            VsCode({}, second).setUp(project);

            const std::string old = toSlashes(first / "include");
            std::string wanted = text;
            wanted.replace(wanted.find(old), old.size(), toSlashes(second / "include"));
            CHECK(readText(properties) == wanted);
        }

        SUBCASE("A file that is not ours")
        {
            const std::string text = "{\n    \"configurations\": [{\"name\": \"Win32\", \"includePath\": [\"C:/steamworks/sdk/include\"]}]\n}\n";
            std::ofstream(properties, std::ios::binary) << text;
            VsCode({}, second).setUp(project);
            CHECK(readText(properties) == text);
        }

        SUBCASE("An empty file")
        {
            VsCode({}, second).setUp(project);
            CHECK(readText(properties).empty());
        }

        CHECK(nlohmann::json::parse(readText(settings)) == nlohmann::json{{"editor.fontSize", 20}});
    }

    TEST_CASE("VS Code: nothing is written and nothing starts when it is not installed")
    {
        const TestFolder folder;
        const VsCode code({}, makeSdk(folder.getPath()));

        CHECK_FALSE(code.isInstalled());
        CHECK_FALSE(code.open(folder.getPath()));
        CHECK_FALSE(std::filesystem::exists(folder.getPath() / ".vscode"));
    }

    TEST_CASE("VS Code: opening prepares the project and says when the program does not start")
    {
        const TestFolder folder;
        const VsCode code(folder.getPath() / "was_removed.exe", makeSdk(folder.getPath()));

        CHECK(code.isInstalled());
        CHECK_FALSE(code.open(folder.getPath()));
        CHECK(std::filesystem::exists(folder.getPath() / ".vscode/c_cpp_properties.json"));
    }
} //namespace vlx::tests

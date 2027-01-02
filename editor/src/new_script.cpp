#include "new_script.hpp"

#include "build_source.hpp"
#include "game_source.hpp"

#include "engine/assets/created_files.hpp"
#include "engine/assets/file_name.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <format>
#include <fstream>
#include <iterator>
#include <span>
#include <system_error>
#include <utility>
#include <vector>

namespace vlx::editor
{
    static std::string readText(const std::filesystem::path& file)
    {
        std::ifstream stream(file, std::ios::binary);
        return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    }

    static bool replaceText(const std::filesystem::path& file, const std::string& text)
    {
        std::filesystem::path temporary = file;
        temporary += ".tmp";

        std::ofstream stream(temporary, std::ios::binary);
        stream << text;
        stream.close();

        std::error_code error;

        if(stream)
            std::filesystem::rename(temporary, file, error);

        if(stream && !error)
            return true;

        VLX_ERROR("Failed to change {}", core::toUtf8(file));
        std::filesystem::remove(temporary, error);
        return false;
    }

    static bool isUpper(char letter)
    {
        return std::isupper(static_cast<unsigned char>(letter)) != 0;
    }

    static std::string toSnakeCase(std::string_view name)
    {
        std::string result;

        for(size_t i = 0; i < name.size(); ++i)
        {
            const bool startsWord = i > 0 && isUpper(name[i]) && name[i - 1] != '_';
            const bool endsAbbreviation = i + 1 < name.size() && std::islower(static_cast<unsigned char>(name[i + 1])) != 0;

            if(startsWord && (!isUpper(name[i - 1]) || endsAbbreviation))
                result += '_';

            result += core::toLower(name[i]);
        }

        return result;
    }

    NewScript::NewScript(std::string_view name, project::Project& project) : m_name(core::trim(name)), m_project(project)
    {

    }

    NewScript::State NewScript::getState() const
    {
        if(m_name.empty())
            return State::NoName;

        if(!hasValidName())
            return State::BadName;

        std::error_code error;

        const std::filesystem::path source = getFile(getSource());
        const bool hasFile = std::filesystem::exists(getFile(getHeader()), error) || std::filesystem::exists(source, error);

        if(hasFile || source == getGameFile() || GameSource(readText(getGameFile())).hasScript(m_name))
            return State::Taken;

        return State::Ready;
    }

    std::string NewScript::getHeader() const
    {
        return toSnakeCase(m_name) + ".hpp";
    }

    std::string NewScript::getSource() const
    {
        return toSnakeCase(m_name) + ".cpp";
    }

    std::optional<NewScript::Created> NewScript::create() const
    {
        constexpr std::string_view k_buildText = R"(cmake_minimum_required(VERSION 3.25)
project(Game LANGUAGES CXX)

find_package(Vellumix REQUIRED)

file(GLOB_RECURSE sources CONFIGURE_DEPENDS scripts/*.cpp)
vlx_add_game_library(game ${sources})
)";

        constexpr std::string_view k_gameText = R"(#include "engine/game.hpp"

void registerGame(vlx::engine::Game& game)
{
}
)";

        if(getState() != State::Ready)
            return std::nullopt;

        engine::assets::CreatedFiles files;

        const auto write = [&files](const std::filesystem::path& file, std::string_view text)
        {
            std::error_code error;
            return std::filesystem::exists(file, error) || files.writeFile(std::as_bytes(std::span(text)), file);
        };

        const std::filesystem::path header = getFile(getHeader());
        const std::filesystem::path source = getFile(getSource());

        if(!files.createFolder(source.parent_path()) || !write(header, makeHeaderText()) || !write(source, makeSourceText()))
            return std::nullopt;

        if(m_project.libraries.empty())
        {
            if(!write(getBuildFile(), k_buildText) || !write(getGameFile(), k_gameText))
                return std::nullopt;

            project::Project project = m_project;
            project.libraries = {"game"};

            if(!project::saveProject(project))
                return std::nullopt;

            m_project.libraries = project.libraries;
        }

        files.keep();
        VLX_INFO("Created the script {} in {}", m_name, core::toUtf8(source));

        Created created{m_name, source, {}, {}};

        if(!addToGame())
        {
            created.missingInGame = std::format("{}\n{}", GameSource::makeInclude(getHeader()), GameSource::makeCall(m_name));
            VLX_WARN("{} was not added to registerGame, these lines are missing there:\n{}", m_name, created.missingInGame);
        }

        if(!addToBuild())
        {
            created.missingInBuild = "scripts/" + getSource();
            VLX_WARN("{} was not added to CMakeLists.txt, this file is missing in vlx_add_game_library: {}", m_name, created.missingInBuild);
        }

        return created;
    }

    bool NewScript::hasValidName() const
    {
        constexpr auto k_reserved = std::to_array<std::string_view>({
            "alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor", "bool", "break", "case", "catch", "char", "char16_t", "char32_t", "char8_t",
            "class", "co_await", "co_return", "co_yield", "compl", "concept", "const", "const_cast", "consteval", "constexpr", "constinit", "continue",
            "decltype", "default", "delete", "do", "double", "dynamic_cast", "else", "enum", "explicit", "export", "extern", "false", "float", "for", "friend",
            "goto", "if", "inline", "int", "long", "mutable", "namespace", "new", "noexcept", "not", "not_eq", "nullptr", "operator", "or", "or_eq", "private",
            "protected", "public", "register", "reinterpret_cast", "requires", "return", "short", "signed", "sizeof", "static", "static_assert", "static_cast",
            "std", "struct", "switch", "template", "this", "thread_local", "throw", "true", "try", "typedef", "typeid", "typename", "union", "unsigned", "using",
            "virtual", "vlx", "void", "volatile", "wchar_t", "while", "xor", "xor_eq"
        });

        const auto isLetter = [](char letter) { return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z'); };
        const auto isAllowed = [&](char letter) { return isLetter(letter) || (letter >= '0' && letter <= '9') || letter == '_'; };

        const bool isReserved = std::ranges::find(k_reserved, m_name) != k_reserved.end();
        const bool fitsFile = engine::assets::toFileName(getHeader()) == getHeader();

        return isLetter(m_name.front()) && std::ranges::all_of(m_name, isAllowed) && !isReserved && fitsFile;
    }

    std::filesystem::path NewScript::getFile(std::string_view name) const
    {
        return m_project.getScriptsDirectory() / core::fromUtf8(name);
    }

    std::filesystem::path NewScript::getGameFile() const
    {
        return getFile("game.cpp");
    }

    std::filesystem::path NewScript::getBuildFile() const
    {
        return m_project.getRoot() / "CMakeLists.txt";
    }

    std::string NewScript::makeHeaderText() const
    {
        std::string guard = toSnakeCase(m_name) + "_HPP";
        std::ranges::transform(guard, guard.begin(), [](char letter) { return static_cast<char>(std::toupper(static_cast<unsigned char>(letter))); });

        return std::format(R"(#ifndef {0}
#define {0}

#include "engine/script/script.hpp"

class {1} : public vlx::engine::script::Script
{{
public:
    void onStart() override;
    void onUpdate(float deltaTime) override;
}};

#endif //{0}
)", guard, m_name);
    }

    std::string NewScript::makeSourceText() const
    {
        return std::format(R"(#include "{0}"

void {1}::onStart()
{{

}}

void {1}::onUpdate(float deltaTime)
{{

}}
)", getHeader(), m_name);
    }

    bool NewScript::addToGame() const
    {
        GameSource game(readText(getGameFile()));
        return game.addScript(m_name, getHeader()) && replaceText(getGameFile(), game.getText());
    }

    bool NewScript::addToBuild() const
    {
        const std::filesystem::path root = m_project.getRoot();
        const std::string text = readText(getBuildFile());

        std::vector<std::string> scripts;
        std::error_code error;

        for(std::filesystem::recursive_directory_iterator entry(m_project.getScriptsDirectory(), error), end; !error && entry != end; entry.increment(error))
            if(entry->path().extension() == ".cpp")
                scripts.push_back(core::toUtf8(entry->path().lexically_relative(root).generic_u8string()));

        BuildSource build(text);

        if(error || !build.addScript("scripts/" + getSource(), std::move(scripts)))
            return false;

        return build.getText() == text || replaceText(getBuildFile(), build.getText());
    }
} //namespace vlx::editor

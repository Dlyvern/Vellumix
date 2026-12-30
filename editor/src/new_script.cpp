#include "new_script.hpp"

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

namespace vlx::editor
{
    static std::string readText(const std::filesystem::path& file)
    {
        std::ifstream stream(file, std::ios::binary);
        return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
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

        if(std::filesystem::exists(getFile(), error) || GameSource(readText(getGameFile())).hasScript(m_name))
            return State::Taken;

        return State::Ready;
    }

    std::string NewScript::getHeader() const
    {
        return toSnakeCase(m_name) + ".hpp";
    }

    std::filesystem::path NewScript::getFile() const
    {
        return m_project.getRoot() / "scripts" / core::fromUtf8(getHeader());
    }

    std::optional<NewScript::Created> NewScript::create() const
    {
        constexpr std::string_view k_buildText = R"(cmake_minimum_required(VERSION 3.25)
project(Game LANGUAGES CXX)

find_package(Vellumix REQUIRED)

vlx_add_game_library(game
    scripts/game.cpp
)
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

        if(!files.createFolder(getFile().parent_path()) || !write(getFile(), makeText()))
            return std::nullopt;

        if(m_project.libraries.empty())
        {
            if(!write(m_project.getRoot() / "CMakeLists.txt", k_buildText) || !write(getGameFile(), k_gameText))
                return std::nullopt;

            project::Project project = m_project;
            project.libraries = {"game"};

            if(!project::saveProject(project))
                return std::nullopt;

            m_project.libraries = project.libraries;
        }

        files.keep();
        VLX_INFO("Created the script {} in {}", m_name, core::toUtf8(getFile()));

        Created created{m_name, getFile(), {}};

        if(!addToGame())
        {
            created.missingLines = std::format("{}\n{}", GameSource::makeInclude(getHeader()), GameSource::makeCall(m_name));
            VLX_WARN("{} was not added to registerGame, these lines are missing there:\n{}", m_name, created.missingLines);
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

    std::filesystem::path NewScript::getGameFile() const
    {
        return m_project.getRoot() / "scripts" / "game.cpp";
    }

    std::string NewScript::makeText() const
    {
        std::string guard = toSnakeCase(m_name) + "_HPP";
        std::ranges::transform(guard, guard.begin(), [](char letter) { return static_cast<char>(std::toupper(static_cast<unsigned char>(letter))); });

        return std::format(R"(#ifndef {0}
#define {0}

#include "engine/script/script.hpp"

class {1} : public vlx::engine::script::Script
{{
public:
    void onStart() override
    {{

    }}

    void onUpdate(float deltaTime) override
    {{

    }}
}};

#endif //{0}
)", guard, m_name);
    }

    bool NewScript::addToGame() const
    {
        const std::filesystem::path file = getGameFile();
        GameSource source(readText(file));

        if(!source.addScript(m_name, getHeader()))
            return false;

        std::filesystem::path temporary = file;
        temporary += ".tmp";

        std::ofstream stream(temporary, std::ios::binary);
        stream << source.getText();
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
} //namespace vlx::editor

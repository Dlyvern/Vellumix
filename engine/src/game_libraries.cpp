#include "engine/game_libraries.hpp"

#include "engine/game.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <fstream>
#include <iterator>
#include <string_view>
#include <utility>

namespace vlx::engine
{
    GameLibraries::GameLibraries(script::ScriptRegistry& scripts, InputMap& input) : m_scripts(scripts), m_input(input)
    {

    }

    GameLibraries::~GameLibraries()
    {
        unload();
    }

    std::optional<GameLibraries::Build> GameLibraries::readBuild(const std::filesystem::path& file)
    {
        constexpr std::string_view k_marker = "VellumixGameLibrary:";

        std::ifstream stream(file, std::ios::binary);
        const std::string content{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};

        const size_t marker = content.find(k_marker);

        if(marker == std::string::npos)
            return std::nullopt;

        const size_t configuration = marker + k_marker.size();
        const size_t separator = content.find(':', configuration);
        const size_t end = content.find(';', configuration);

        if(separator == std::string::npos || end == std::string::npos || separator > end)
            return std::nullopt;

        return Build{content.substr(configuration, separator - configuration), content.substr(separator + 1, end - separator - 1)};
    }

    bool GameLibraries::load(const std::filesystem::path& file)
    {
        auto library = platform::SharedLibrary::load(file);

        if(!library)
            return false;

        auto* const registerLibrary = library->find<decltype(registerGame)>("registerGame");

        if(!registerLibrary)
        {
            VLX_ERROR("{} has no function registerGame(vlx::engine::Game& game)", core::toUtf8(file));
            return false;
        }

        m_scripts.setOwner(library.get());
        m_input.setOwner(library.get());

        Game game{m_scripts, m_input};
        registerLibrary(game);

        m_scripts.setOwner(nullptr);
        m_input.setOwner(nullptr);

        m_libraries.push_back(std::move(library));
        return true;
    }

    void GameLibraries::unload()
    {
        while(!m_libraries.empty())
        {
            m_scripts.removeOwner(m_libraries.back().get());
            m_input.removeOwner(m_libraries.back().get());
            m_libraries.pop_back();
        }
    }
} //namespace vlx::engine

#ifndef VLX_ENGINE_GAME_LIBRARIES_HPP
#define VLX_ENGINE_GAME_LIBRARIES_HPP

#include "engine/input/input_map.hpp"
#include "engine/script/script_registry.hpp"

#include "vellumix/platform/shared_library.hpp"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vlx::engine
{
    class GameLibraries
    {
    public:
        struct Build
        {
            std::string configuration;
            std::string headers;

            bool operator==(const Build&) const = default;
        };

        GameLibraries(script::ScriptRegistry& scripts, InputMap& input);
        ~GameLibraries();
        GameLibraries(const GameLibraries&) = delete;
        GameLibraries& operator=(const GameLibraries&) = delete;

        static std::optional<Build> readBuild(const std::filesystem::path& file);

        bool load(const std::filesystem::path& file);
        void unload();

    private:
        script::ScriptRegistry& m_scripts;
        InputMap& m_input;
        std::vector<std::unique_ptr<platform::SharedLibrary>> m_libraries;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_GAME_LIBRARIES_HPP

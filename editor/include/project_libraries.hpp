#ifndef VLX_EDITOR_PROJECT_LIBRARIES_HPP
#define VLX_EDITOR_PROJECT_LIBRARIES_HPP

#include "engine/game_libraries.hpp"
#include "engine/input/input_map.hpp"
#include "engine/script/script_registry.hpp"

#include "vellumix/project/project.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace vlx::editor
{
    class ProjectLibraries
    {
    public:
        struct Built
        {
            std::filesystem::path folder;
            std::vector<std::filesystem::path> files;
            std::string problem;
        };

        static Built findBuilt(const project::Project& project, const std::filesystem::path& sdk);

        ProjectLibraries(engine::script::ScriptRegistry& scripts, engine::InputMap& input, std::filesystem::path sdk);
        ~ProjectLibraries();
        ProjectLibraries(const ProjectLibraries&) = delete;
        ProjectLibraries& operator=(const ProjectLibraries&) = delete;

        bool load(const project::Project& project);
        void unload();

    private:
        bool copy(const project::Project& project, const std::filesystem::path& built);
        void removeOldCopy(const project::Project& project, const std::filesystem::path& folder) const;

        engine::GameLibraries m_libraries;
        const std::filesystem::path m_sdk;
        std::filesystem::path m_copy;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_PROJECT_LIBRARIES_HPP

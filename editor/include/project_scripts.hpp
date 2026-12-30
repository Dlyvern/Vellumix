#ifndef VLX_EDITOR_PROJECT_SCRIPTS_HPP
#define VLX_EDITOR_PROJECT_SCRIPTS_HPP

#include "build_errors.hpp"
#include "project_libraries.hpp"

#include "engine/input/input_map.hpp"
#include "engine/script/script_registry.hpp"

#include "vellumix/platform/child_process.hpp"
#include "vellumix/project/project.hpp"

#include <chrono>
#include <filesystem>
#include <map>
#include <memory>
#include <vector>

namespace vlx::editor
{
    class ProjectScripts
    {
    public:
        enum class State
        {
            None,
            Building,
            Failed,
            Ready,
            WaitsForStop
        };

        ProjectScripts(engine::script::ScriptRegistry& scripts, engine::InputMap& input, const project::Project& project, std::filesystem::path sdk);
        ~ProjectScripts();
        ProjectScripts(const ProjectScripts&) = delete;
        ProjectScripts& operator=(const ProjectScripts&) = delete;

        void build();
        void buildChanges();
        void setPlaying(bool playing);
        void update();

        State getState() const;
        bool isBuilding() const;
        bool canPlay() const;
        const std::vector<BuildError>& getErrors() const;

    private:
        using Clock = std::chrono::steady_clock;
        using Sources = std::map<std::filesystem::path, std::filesystem::file_time_type>;

        Sources findSources() const;
        std::vector<BuildError> readErrors() const;
        void loadBuilt();
        void fail(std::vector<BuildError> errors);

        const project::Project& m_project;
        const std::filesystem::path m_sdk;
        ProjectLibraries m_libraries;

        std::unique_ptr<platform::ChildProcess> m_process;
        std::filesystem::path m_output;
        Clock::time_point m_start;
        Sources m_sources;

        State m_state{State::None};
        bool m_playing{false};
        std::vector<BuildError> m_errors;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_PROJECT_SCRIPTS_HPP

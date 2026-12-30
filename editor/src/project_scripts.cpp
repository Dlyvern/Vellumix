#include "project_scripts.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/platform/build_tools.hpp"

#include <algorithm>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

namespace vlx::editor
{
    static std::string readText(const std::filesystem::path& file)
    {
        std::ifstream stream(file, std::ios::binary);
        std::string text{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};

        try
        {
            core::fromUtf8(text);
        }
        catch(const std::system_error&)
        {
            std::ranges::replace_if(text, [](char letter) { return static_cast<unsigned char>(letter) > 127; }, '?');
        }

        return text;
    }

    ProjectScripts::ProjectScripts(engine::script::ScriptRegistry& scripts, engine::InputMap& input, const project::Project& project, std::filesystem::path sdk)
        : m_project(project), m_sdk(std::move(sdk)), m_libraries(scripts, input, m_sdk)
    {

    }

    ProjectScripts::~ProjectScripts()
    {
        if(m_process)
            m_process->terminate();
    }

    void ProjectScripts::build()
    {
        if(m_project.libraries.empty() || m_process)
            return;

        m_sources = findSources();
        m_start = Clock::now();

        const std::filesystem::path cmake = platform::findCMake();
        const std::string problem = ProjectLibraries::findBuilt(m_project, m_sdk).problem;
        const std::optional<engine::GameLibraries::Build> engineBuild = engine::GameLibraries::readBuild(m_sdk / "library_build.cpp");

        if(cmake.empty() && problem.empty())
        {
            loadBuilt();
            return;
        }

        if(cmake.empty() || !engineBuild)
        {
            fail({{.text = engineBuild ? "CMake was not found. Install Visual Studio with \"Desktop development with C++\", it brings CMake and the compiler." : problem}});
            return;
        }

        const std::filesystem::path folder = m_project.getLibrariesDirectory() / "build";
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        m_output = folder / (engineBuild->configuration + ".txt");

        platform::ChildProcessDesc desc;
        desc.executable = cmake;
        desc.arguments = {"-DPROJECT=" + core::toUtf8(m_project.getRoot()), "-P", core::toUtf8(m_sdk / "BuildScripts.cmake")};
        desc.workingDirectory = m_project.getRoot();
        desc.logFile = m_output;
        desc.endWithParent = true;

        m_process = platform::ChildProcess::start(desc);

        if(m_process)
            m_state = State::Building;
        else
            fail({{.text = "The build could not be started, the log says why."}});
    }

    void ProjectScripts::buildChanges()
    {
        if(!m_project.libraries.empty() && !m_process && findSources() != m_sources)
            build();
    }

    void ProjectScripts::setPlaying(bool playing)
    {
        m_playing = playing;
    }

    void ProjectScripts::update()
    {
        if(m_state == State::WaitsForStop && !m_playing)
            loadBuilt();

        if(!m_process || m_process->isRunning())
            return;

        const bool succeeded = m_process->getExitCode() == 0;
        m_process.reset();

        if(findSources() != m_sources)
        {
            build();
            return;
        }

        if(!succeeded)
        {
            fail(readErrors());
            return;
        }

        VLX_INFO("The scripts of {} are built, it took {:.1f} s", m_project.name, std::chrono::duration<float>(Clock::now() - m_start).count());
        loadBuilt();
    }

    ProjectScripts::State ProjectScripts::getState() const
    {
        return m_state;
    }

    bool ProjectScripts::isBuilding() const
    {
        return m_state == State::Building;
    }

    bool ProjectScripts::canPlay() const
    {
        return m_state == State::None || m_state == State::Ready;
    }

    const std::vector<BuildError>& ProjectScripts::getErrors() const
    {
        return m_errors;
    }

    ProjectScripts::Sources ProjectScripts::findSources() const
    {
        const std::filesystem::path root = m_project.getRoot();

        Sources sources;
        std::error_code error;

        const auto add = [&](const std::filesystem::path& file) { sources[file] = std::filesystem::last_write_time(file, error); };
        add(root / "CMakeLists.txt");

        for(auto entry = std::filesystem::recursive_directory_iterator(root / "scripts", error); entry != std::filesystem::recursive_directory_iterator(); entry.increment(error))
            if(entry->is_regular_file(error))
                add(entry->path());

        return sources;
    }

    std::vector<BuildError> ProjectScripts::readErrors() const
    {
        std::vector<BuildError> errors = readBuildErrors(readText(m_output));

        if(errors.empty())
            errors.push_back({.text = std::format("The build failed without naming an error. Its whole output is in {}", core::toUtf8(m_output))});

        for(BuildError& error : errors)
        {
            if(error.file.empty())
                continue;

            std::error_code problem;
            const std::filesystem::path file = m_project.getRoot() / core::fromUtf8(error.file);
            const std::filesystem::path relative = std::filesystem::relative(file, m_project.getRoot(), problem);

            if(!problem && !relative.empty() && *relative.begin() != "..")
                error.file = core::toUtf8(relative.generic_u8string());
        }

        return errors;
    }

    void ProjectScripts::loadBuilt()
    {
        m_errors.clear();

        if(m_playing)
        {
            VLX_INFO("The new scripts are loaded after Stop");
            m_state = State::WaitsForStop;
            return;
        }

        if(!m_libraries.load(m_project))
        {
            const std::string problem = ProjectLibraries::findBuilt(m_project, m_sdk).problem;
            fail({{.text = problem.empty() ? "The scripts are built, but they could not be loaded. The log says why." : problem}});
            return;
        }

        m_state = State::Ready;
    }

    void ProjectScripts::fail(std::vector<BuildError> errors)
    {
        m_errors = std::move(errors);
        m_state = State::Failed;

        VLX_ERROR("The scripts of {} are not ready", m_project.name);

        for(const BuildError& error : m_errors)
            VLX_ERROR("{}{}{}", error.getPlace(), error.file.empty() ? "" : ": ", error.text);
    }
} //namespace vlx::editor

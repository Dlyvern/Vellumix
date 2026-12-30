#include "project_libraries.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/platform/shared_library.hpp"

#include <format>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

namespace vlx::editor
{
    using platform::SharedLibrary;

    ProjectLibraries::ProjectLibraries(engine::script::ScriptRegistry& scripts, engine::InputMap& input, std::filesystem::path sdk)
        : m_libraries(scripts, input), m_sdk(std::move(sdk))
    {

    }

    ProjectLibraries::~ProjectLibraries()
    {
        unload();
    }

    bool ProjectLibraries::load(const project::Project& project)
    {
        unload();

        if(project.libraries.empty())
            return true;

        const Built built = findBuilt(project, m_sdk);

        if(!built.problem.empty())
        {
            VLX_ERROR("The scripts of {} are not loaded: {}", core::toUtf8(project.file), built.problem);
            return false;
        }

        if(!copy(project, built.folder))
            return false;

        for(const std::string& name : project.libraries)
        {
            if(!m_libraries.load(m_copy / SharedLibrary::getFileName(name)))
            {
                unload();
                return false;
            }

            VLX_INFO("Loaded the scripts of {}", core::toUtf8(built.folder / SharedLibrary::getFileName(name)));
        }

        return true;
    }

    void ProjectLibraries::unload()
    {
        m_libraries.unload();

        if(m_copy.empty())
            return;

        std::error_code error;
        std::filesystem::remove_all(m_copy, error);
        m_copy.clear();
    }

    ProjectLibraries::Built ProjectLibraries::findBuilt(const project::Project& project, const std::filesystem::path& sdk)
    {
        Built built;

        if(project.libraries.empty())
            return built;

        const std::optional<engine::GameLibraries::Build> engineBuild = engine::GameLibraries::readBuild(sdk / "library_build.cpp");

        if(!engineBuild)
        {
            built.problem = "The folder \"sdk\" beside the editor is missing or damaged.";
            return built;
        }

        std::error_code error;
        built.folder = project.getLibrariesDirectory() / engineBuild->configuration;

        for(const std::string& name : project.libraries)
        {
            const std::filesystem::path file = SharedLibrary::getFileName(name);

            if(!std::filesystem::is_regular_file(built.folder / file, error))
                built.problem = std::format("{} is missing. Build the scripts for the {} editor first.", core::toUtf8(file), engineBuild->configuration);
            else if(engine::GameLibraries::readBuild(built.folder / file) != engineBuild)
                built.problem = std::format("{} was built for another version of the engine. Build the scripts again.", core::toUtf8(file));

            if(!built.problem.empty())
                return built;
        }

        const std::filesystem::path extension = SharedLibrary::getFileName(project.libraries.front()).extension();

        for(const auto& entry : std::filesystem::directory_iterator(built.folder, error))
            if(entry.is_regular_file(error) && entry.path().extension() == extension)
                built.files.push_back(entry.path());

        return built;
    }

    bool ProjectLibraries::copy(const project::Project& project, const std::filesystem::path& built)
    {
        const std::filesystem::path copies = project.getLibrariesDirectory() / "loaded";

        try
        {
            std::filesystem::create_directories(copies);

            for(const auto& entry : std::filesystem::directory_iterator(copies))
                removeOldCopy(project, entry.path());

            int number = 1;

            while(!std::filesystem::create_directory(copies / std::to_string(number)))
                ++number;

            m_copy = copies / std::to_string(number);

            for(const auto& entry : std::filesystem::directory_iterator(built))
                if(entry.is_regular_file() && entry.path().extension() != ".ilk")
                    std::filesystem::copy_file(entry.path(), m_copy / entry.path().filename());

            return true;
        }
        catch(const std::filesystem::filesystem_error& error)
        {
            VLX_ERROR("Failed to copy the scripts in {}: {}", core::toUtf8(built), error.code().message());
            unload();
            return false;
        }
    }

    void ProjectLibraries::removeOldCopy(const project::Project& project, const std::filesystem::path& folder) const
    {
        std::error_code error;

        for(const std::string& name : project.libraries)
        {
            std::filesystem::remove(folder / SharedLibrary::getFileName(name), error);

            if(error)
                return;
        }

        std::filesystem::remove_all(folder, error);
    }
} //namespace vlx::editor

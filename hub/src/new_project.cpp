#include "new_project.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <cstddef>
#include <system_error>
#include <utility>

namespace vlx::folio
{
    NewProject::NewProject(std::string_view name, std::filesystem::path folder) : m_folder(std::move(folder))
    {
        const size_t first = name.find_first_not_of(' ');

        if(first != std::string_view::npos)
            m_name = name.substr(first, name.find_last_not_of(' ') - first + 1);
    }

    bool NewProject::canUseFolder(const std::filesystem::path& folder)
    {
        std::error_code error;
        const std::filesystem::file_status status = std::filesystem::status(folder, error);

        return folder.is_absolute() && (!std::filesystem::exists(status) || std::filesystem::is_directory(status));
    }

    NewProject::State NewProject::getState() const
    {
        if(m_name.empty())
            return State::NoName;

        if(!hasValidName())
            return State::BadName;

        if(m_folder.empty())
            return State::NoFolder;

        if(!canUseFolder(m_folder))
            return State::BadFolder;

        std::error_code error;
        const std::filesystem::path root = getRoot();

        if(std::filesystem::exists(root, error) && !std::filesystem::is_empty(root, error))
            return State::Taken;

        return State::Ready;
    }

    std::filesystem::path NewProject::getFile() const
    {
        std::filesystem::path file = getRoot() / core::fromUtf8(m_name);
        file += project::k_projectExtension;
        return file.make_preferred();
    }

    std::optional<project::Project> NewProject::create() const
    {
        if(getState() != State::Ready)
            return std::nullopt;

        project::Project project;
        project.name = m_name;
        project.engineVersion = VLX_FOLIO_ENGINE_VERSION;
        project.file = getFile();

        const std::filesystem::path root = project.getRoot();
        const std::filesystem::path assets = project.getAssetsDirectory();

        std::error_code error;
        const bool rootExisted = std::filesystem::exists(root, error);
        std::filesystem::create_directories(assets, error);

        if(error)
            VLX_ERROR("Failed to create {}: {}", core::toUtf8(assets), error.message());
        else if(project::saveProject(project))
            return project;

        std::filesystem::remove(assets, error);

        if(!rootExisted)
            std::filesystem::remove(root, error);

        return std::nullopt;
    }

    bool NewProject::hasValidName() const
    {
        constexpr std::string_view k_forbidden = "\\/:*?\"<>|";

        return m_name.back() != '.' && std::ranges::none_of(m_name, [&](char character)
        {
            return static_cast<unsigned char>(character) < 32 || k_forbidden.find(character) != std::string_view::npos;
        });
    }

    std::filesystem::path NewProject::getRoot() const
    {
        return m_folder / core::fromUtf8(m_name);
    }
} //namespace vlx::folio

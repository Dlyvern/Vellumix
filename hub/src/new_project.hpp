#ifndef VLX_FOLIO_NEW_PROJECT_HPP
#define VLX_FOLIO_NEW_PROJECT_HPP

#include "vellumix/project/project.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace vlx::folio
{
    class NewProject
    {
    public:
        enum class State
        {
            NoName,
            BadName,
            NoFolder,
            BadFolder,
            Taken,
            Ready
        };

        NewProject(std::string_view name, std::filesystem::path folder);

        static bool canUseFolder(const std::filesystem::path& folder);

        State getState() const;
        std::filesystem::path getFile() const;
        std::optional<project::Project> create() const;

    private:
        bool hasValidName() const;
        std::filesystem::path getRoot() const;

        std::string m_name;
        std::filesystem::path m_folder;
    };
} //namespace vlx::folio

#endif //VLX_FOLIO_NEW_PROJECT_HPP

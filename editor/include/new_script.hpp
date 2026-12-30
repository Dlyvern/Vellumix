#ifndef VLX_EDITOR_NEW_SCRIPT_HPP
#define VLX_EDITOR_NEW_SCRIPT_HPP

#include "vellumix/project/project.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace vlx::editor
{
    class NewScript
    {
    public:
        enum class State
        {
            NoName,
            BadName,
            Taken,
            Ready
        };

        struct Created
        {
            std::string name;
            std::filesystem::path file;
            std::string missingLines;
        };

        NewScript(std::string_view name, project::Project& project);

        State getState() const;
        std::string getHeader() const;
        std::filesystem::path getFile() const;

        std::optional<Created> create() const;

    private:
        bool hasValidName() const;
        std::filesystem::path getGameFile() const;
        std::string makeText() const;
        bool addToGame() const;

        std::string m_name;
        project::Project& m_project;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_NEW_SCRIPT_HPP

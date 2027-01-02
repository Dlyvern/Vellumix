#include "vellumix/project/project.hpp"

namespace vlx::project
{
    std::filesystem::path Project::getRoot() const
    {
        return file.parent_path();
    }

    std::filesystem::path Project::getAssetsDirectory() const
    {
        return getRoot() / "assets";
    }

    std::filesystem::path Project::getScriptsDirectory() const
    {
        return getRoot() / "scripts";
    }

    std::filesystem::path Project::getSettingsFile() const
    {
        return getRoot() / "Config" / "settings.ini";
    }

    std::filesystem::path Project::getLibrariesDirectory() const
    {
        return getRoot() / ".vlxcache" / "scripts";
    }
} //namespace vlx::project
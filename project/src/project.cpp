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
} //namespace vlx::project
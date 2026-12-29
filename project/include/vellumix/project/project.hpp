#ifndef VLX_PROJECT_PROJECT_HPP
#define VLX_PROJECT_PROJECT_HPP

#include <filesystem>
#include <string>
#include <string_view>

namespace vlx::project
{
    inline constexpr std::string_view k_projectExtension = ".vlxproject";

    struct Project
    {
        std::string name;
        std::string engineVersion;
        std::string defaultScene;
        std::filesystem::path file;

        std::filesystem::path getRoot() const;
        std::filesystem::path getAssetsDirectory() const;
        std::filesystem::path getSettingsFile() const;
    };

    bool loadProject(const std::filesystem::path& path, Project& out);
    bool saveProject(const Project& project);
} //namespace vlx::project

#endif //VLX_PROJECT_PROJECT_HPP
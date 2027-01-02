#ifndef VLX_ENGINE_ASSETS_MATERIAL_PATH_HPP
#define VLX_ENGINE_ASSETS_MATERIAL_PATH_HPP

#include <filesystem>
#include <string>
#include <unordered_map>
#include <utility>

namespace vlx::engine::assets
{
    struct MaterialPath
    {
        std::filesystem::path file;
        std::filesystem::path parent;

        MaterialPath() = default;

        MaterialPath(std::filesystem::path file, std::filesystem::path parent = {}) : file(std::move(file)), parent(std::move(parent))
        {

        }

        bool operator==(const MaterialPath&) const = default;
    };

    using MaterialPaths = std::unordered_map<std::string, MaterialPath>;
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_MATERIAL_PATH_HPP

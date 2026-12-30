#ifndef VLX_ENGINE_PACK_PACK_SCENE_HPP
#define VLX_ENGINE_PACK_PACK_SCENE_HPP

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace vlx::engine
{
    struct PackScene
    {
        std::string text;
        std::vector<assets::AssetId> models;
        size_t missingCount{0};
        bool hasCamera{false};

        static std::optional<PackScene> read(const std::filesystem::path& scene, const assets::AssetDatabase& database);
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PACK_PACK_SCENE_HPP

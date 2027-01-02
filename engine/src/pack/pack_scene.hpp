#ifndef VLX_ENGINE_PACK_PACK_SCENE_HPP
#define VLX_ENGINE_PACK_PACK_SCENE_HPP

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/cell_info.hpp"
#include "engine/cell_place.hpp"

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace vlx::engine
{
    struct PackScene
    {
        struct Cell
        {
            std::string text;
            CellInfo info;
        };

        std::string text;
        std::map<CellPlace, Cell> cells;
        std::vector<assets::AssetId> models;
        size_t missingCount{0};
        bool hasCamera{false};
        bool loadsEverything{false};

        static std::optional<PackScene> read(const std::filesystem::path& scene, const assets::AssetDatabase& database);
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PACK_PACK_SCENE_HPP

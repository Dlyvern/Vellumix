#ifndef VLX_ENGINE_CELL_INFO_HPP
#define VLX_ENGINE_CELL_INFO_HPP

#include "engine/assets/asset_id.hpp"

#include "vellumix/math/aabb.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace vlx::engine
{
    enum class CellState
    {
        Unloaded,
        Loading,
        Loaded,
        Unloading
    };

    struct CellInfo
    {
        size_t objectCount{0};
        math::AABB bounds;
        std::vector<assets::AssetId> models;
        std::optional<std::vector<assets::AssetId>> groups;
        double lastOrder{0.0};
        std::string heights;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_CELL_INFO_HPP

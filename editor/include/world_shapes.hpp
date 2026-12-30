#ifndef VLX_EDITOR_WORLD_SHAPES_HPP
#define VLX_EDITOR_WORLD_SHAPES_HPP

#include "engine/asset_store.hpp"
#include "engine/cell_place.hpp"
#include "engine/map_tile.hpp"
#include "engine/scene.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

namespace vlx::editor
{
    using MapTiles = std::map<engine::CellPlace, engine::MapTile>;

    class WorldShapes
    {
    public:
        explicit WorldShapes(const engine::AssetStore& assets);

        void clear();
        void start(engine::Scene& scene, uint32_t side);
        bool update(std::chrono::steady_clock::time_point end);

        bool isBuilding() const;
        const MapTiles& getTiles() const;

    private:
        void add(engine::Entity entity);

        const engine::AssetStore& m_assets;
        std::vector<engine::Entity> m_entities;
        size_t m_next{0};
        bool m_building{false};
        uint32_t m_side{engine::MapTile::k_savedSide};
        MapTiles m_unfinished;
        MapTiles m_tiles;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_WORLD_SHAPES_HPP

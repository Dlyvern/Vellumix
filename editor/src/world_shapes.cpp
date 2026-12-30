#include "world_shapes.hpp"

#include "engine/components/static_mesh.hpp"

#include "vellumix/math/aabb.hpp"

#include <algorithm>
#include <optional>
#include <utility>

namespace vlx::editor
{
    using engine::CellPlace;

    WorldShapes::WorldShapes(const engine::AssetStore& assets) : m_assets(assets)
    {

    }

    void WorldShapes::clear()
    {
        m_entities.clear();
        m_building = false;
        m_unfinished.clear();
        m_tiles.clear();
    }

    void WorldShapes::start(engine::Scene& scene, uint32_t side)
    {
        m_side = side;
        m_next = 0;
        m_building = true;
        m_unfinished.clear();
        m_entities.clear();
        scene.each<engine::components::StaticMesh>([this](engine::Entity entity, const engine::components::StaticMesh&) { m_entities.push_back(entity); });
    }

    bool WorldShapes::update(std::chrono::steady_clock::time_point end)
    {
        constexpr size_t k_objectsPerCheck = 64;

        if(!m_building)
            return false;

        for(size_t count = 1; m_next < m_entities.size(); ++count)
        {
            add(m_entities[m_next++]);

            if(count % k_objectsPerCheck == 0 && std::chrono::steady_clock::now() >= end)
                return false;
        }

        m_building = false;
        m_entities.clear();
        m_tiles = std::exchange(m_unfinished, {});
        return true;
    }

    bool WorldShapes::isBuilding() const
    {
        return m_building;
    }

    const MapTiles& WorldShapes::getTiles() const
    {
        return m_tiles;
    }

    void WorldShapes::add(engine::Entity entity)
    {
        const auto* staticMesh = entity.isValid() ? entity.get<engine::components::StaticMesh>() : nullptr;
        const engine::Mesh* mesh = staticMesh ? m_assets.get(staticMesh->mesh) : nullptr;

        if(!mesh)
            return;

        const math::AABB box = math::transform(mesh->bounds, entity.getWorldMatrix());
        const std::optional<CellPlace> first = CellPlace::find(box.min);
        const std::optional<CellPlace> last = CellPlace::find(box.max);
        const bool coversCells = std::min(box.max.x - box.min.x, box.max.z - box.min.z) > CellPlace::k_size;

        if(!first || !last || coversCells)
            return;

        for(int32_t z = first->z; z <= last->z; ++z)
        {
            for(int32_t x = first->x; x <= last->x; ++x)
            {
                const CellPlace place{x, z};
                m_unfinished.try_emplace(place, place, m_side).first->second.add(box);
            }
        }
    }
} //namespace vlx::editor

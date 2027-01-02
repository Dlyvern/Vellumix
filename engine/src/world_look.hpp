#ifndef VLX_ENGINE_WORLD_LOOK_HPP
#define VLX_ENGINE_WORLD_LOOK_HPP

#include "scene_look.hpp"

#include "engine/cell_place.hpp"

#include "vellumix/math/aabb.hpp"

#include <map>
#include <optional>
#include <vector>

namespace vlx::engine
{
    class WorldLook
    {
    public:
        using Cells = std::map<CellPlace, std::optional<SceneLook>>;

        WorldLook() = default;
        WorldLook(SceneLook always, Cells cells = {});

        void setCell(const CellPlace& place, std::optional<SceneLook> look);
        void update(const WorldLook& now);

        std::vector<math::AABB> findDifferences(const WorldLook& now) const;
        std::vector<math::AABB> findCellDifferences(const Cells& now) const;

        const SceneLook& getAlways() const;
        const Cells& getCells() const;
        SceneLook flatten() const;

        bool operator==(const WorldLook&) const = default;

    private:
        struct Compared
        {
            std::vector<SceneLook::Object> before;
            std::vector<SceneLook::Object> now;

            std::vector<math::AABB> findDifferences();
        };

        static void add(std::vector<SceneLook::Object>& objects, const SceneLook& look);
        void addCells(const Cells& now, Compared& compared) const;

        SceneLook m_always;
        Cells m_cells;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_WORLD_LOOK_HPP

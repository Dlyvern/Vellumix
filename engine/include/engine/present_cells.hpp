#ifndef VLX_ENGINE_PRESENT_CELLS_HPP
#define VLX_ENGINE_PRESENT_CELLS_HPP

#include "engine/cell_place.hpp"

#include "vellumix/math/aabb.hpp"

#include <cstdint>
#include <map>
#include <optional>

namespace vlx::engine
{
    struct PresentCell
    {
        std::optional<math::AABB> bounds;
        bool isComplete{false};
    };

    class PresentCells
    {
    public:
        using Cells = std::map<CellPlace, PresentCell>;

        void set(Cells cells);
        void reassign(Cells cells);
        void clear();

        const Cells& getAll() const;
        bool isComplete(const CellPlace& place) const;
        uint64_t getRevision() const;
        uint64_t getAssignment() const;

    private:
        Cells m_cells;
        uint64_t m_revision{0};
        uint64_t m_assignment{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PRESENT_CELLS_HPP

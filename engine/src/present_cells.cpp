#include "engine/present_cells.hpp"

#include <utility>

namespace vlx::engine
{
    void PresentCells::set(Cells cells)
    {
        m_cells = std::move(cells);
        ++m_revision;
    }

    void PresentCells::reassign(Cells cells)
    {
        set(std::move(cells));
        ++m_assignment;
    }

    void PresentCells::clear()
    {
        set({});
    }

    const PresentCells::Cells& PresentCells::getAll() const
    {
        return m_cells;
    }

    bool PresentCells::isComplete(const CellPlace& place) const
    {
        const auto found = m_cells.find(place);
        return found != m_cells.end() && found->second.isComplete;
    }

    uint64_t PresentCells::getRevision() const
    {
        return m_revision;
    }

    uint64_t PresentCells::getAssignment() const
    {
        return m_assignment;
    }
} //namespace vlx::engine

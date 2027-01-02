#ifndef VLX_ENGINE_ARRIVED_CELLS_HPP
#define VLX_ENGINE_ARRIVED_CELLS_HPP

#include "engine/cell_place.hpp"
#include "engine/present_cells.hpp"

#include <cstddef>
#include <cstdint>
#include <set>

namespace vlx::engine
{
    class ArrivedCells
    {
    public:
        void leave(const PresentCells& present, bool isOtherScene);
        void arrive(const PresentCells& present, const std::set<CellPlace>& unfinished);
        void reset(const PresentCells& present, const std::set<CellPlace>& unfinished);

        bool contains(const CellPlace& place) const;
        bool isTracked(const CellPlace& place) const;
        size_t getCount() const;
        const std::set<CellPlace>& getNew() const;
        const std::set<CellPlace>& getLeft() const;

    private:
        std::set<CellPlace> m_tracked;
        std::set<CellPlace> m_new;
        std::set<CellPlace> m_left;
        uint64_t m_leftRevision{0};
        uint64_t m_arrivedRevision{0};
        bool m_hasUnfinished{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_ARRIVED_CELLS_HPP

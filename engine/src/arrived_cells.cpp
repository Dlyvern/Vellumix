#include "arrived_cells.hpp"

namespace vlx::engine
{
    void ArrivedCells::leave(const PresentCells& present, bool isOtherScene)
    {
        m_tracked.merge(m_new);
        m_new.clear();
        m_left.clear();

        if(!isOtherScene && present.getRevision() == m_leftRevision)
            return;

        std::erase_if(m_tracked, [&](const CellPlace& place)
        {
            if(!isOtherScene && present.isComplete(place))
                return false;

            m_left.insert(place);
            return true;
        });

        m_leftRevision = present.getRevision();
        m_hasUnfinished = true;
    }

    void ArrivedCells::arrive(const PresentCells& present, const std::set<CellPlace>& unfinished)
    {
        if(!m_hasUnfinished && present.getRevision() == m_arrivedRevision)
            return;

        m_hasUnfinished = false;
        m_arrivedRevision = present.getRevision();

        for(const auto& [place, cell] : present.getAll())
        {
            if(!cell.isComplete || contains(place))
                continue;

            if(unfinished.contains(place))
                m_hasUnfinished = true;
            else
                m_new.insert(place);
        }
    }

    void ArrivedCells::reset(const PresentCells& present, const std::set<CellPlace>& unfinished)
    {
        m_tracked.clear();
        m_new.clear();
        m_hasUnfinished = true;
        arrive(present, unfinished);

        m_tracked.merge(m_new);
    }

    bool ArrivedCells::contains(const CellPlace& place) const
    {
        return m_tracked.contains(place) || m_new.contains(place);
    }

    bool ArrivedCells::isTracked(const CellPlace& place) const
    {
        return m_tracked.contains(place);
    }

    size_t ArrivedCells::getCount() const
    {
        return m_tracked.size() + m_new.size();
    }

    const std::set<CellPlace>& ArrivedCells::getNew() const
    {
        return m_new;
    }

    const std::set<CellPlace>& ArrivedCells::getLeft() const
    {
        return m_left;
    }
} //namespace vlx::engine

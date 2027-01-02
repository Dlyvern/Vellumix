#include "engine/touch_list.hpp"

#include <functional>
#include <utility>

namespace vlx::engine
{
    size_t TouchList::PairHash::operator()(const Pair& pair) const
    {
        const uint64_t both = uint64_t{pair.listener.getId().index} << 32 | pair.other.getId().index;
        return std::hash<uint64_t>()(both * 2 + (pair.isTrigger ? 1 : 0));
    }

    void TouchList::forgetChanges()
    {
        m_changes.clear();
    }

    void TouchList::start(const physics::Touch& touch, const Side& first, const Side& second)
    {
        if(touch.id.index >= m_pairsOfTouch.size())
            m_pairsOfTouch.resize(touch.id.index + 1);

        std::vector<Pair>& pairs = m_pairsOfTouch[touch.id.index];
        pairs.clear();

        if(first.entity == second.entity)
            return;

        addSide(pairs, first, {second.entity, second.part, touch.secondPoint, -touch.normal, touch.speed}, touch.isTrigger);
        addSide(pairs, second, {first.entity, first.part, touch.firstPoint, touch.normal, touch.speed}, touch.isTrigger);
    }

    void TouchList::end(physics::TouchId id)
    {
        for(const Pair& pair : std::exchange(m_pairsOfTouch[id.index], {}))
            remove(pair);
    }

    void TouchList::loseAll()
    {
        for(const std::vector<Pair>& pairs : m_pairsOfTouch)
            m_lost.insert(m_lost.end(), pairs.begin(), pairs.end());

        m_pairsOfTouch.clear();
    }

    void TouchList::endLost()
    {
        for(const Pair& pair : std::exchange(m_lost, {}))
            remove(pair);
    }

    std::span<const TouchChange> TouchList::getChanges() const
    {
        return m_changes;
    }

    void TouchList::addSide(std::vector<Pair>& pairs, const Side& own, const Collision& hit, bool isTrigger)
    {
        add(pairs.emplace_back(own.entity, hit.entity, isTrigger), hit);

        if(own.part != own.entity)
            add(pairs.emplace_back(own.part, hit.entity, isTrigger), hit);
    }

    void TouchList::add(const Pair& pair, const Collision& hit)
    {
        if(++m_counts[pair] == 1)
            m_changes.push_back({pair.listener, hit, pair.isTrigger, false});
    }

    void TouchList::remove(const Pair& pair)
    {
        const auto count = m_counts.find(pair);

        if(--count->second > 0)
            return;

        m_counts.erase(count);
        m_changes.push_back({pair.listener, {.entity = pair.other}, pair.isTrigger, true});
    }
} //namespace vlx::engine

#ifndef VLX_ENGINE_TOUCH_LIST_HPP
#define VLX_ENGINE_TOUCH_LIST_HPP

#include "engine/collision.hpp"
#include "engine/entity.hpp"

#include "vellumix/physics/touch.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    struct TouchChange
    {
        Entity listener;
        Collision hit;
        bool isTrigger{false};
        bool hasEnded{false};
    };

    class TouchList
    {
    public:
        struct Side
        {
            Entity entity;
            Entity part;
        };

        void forgetChanges();
        void start(const physics::Touch& touch, const Side& first, const Side& second);
        void end(physics::TouchId id);
        void loseAll();
        void endLost();

        std::span<const TouchChange> getChanges() const;

    private:
        struct Pair
        {
            Entity listener;
            Entity other;
            bool isTrigger{false};

            bool operator==(const Pair&) const = default;
        };

        struct PairHash
        {
            size_t operator()(const Pair& pair) const;
        };

        void addSide(std::vector<Pair>& pairs, const Side& own, const Collision& hit, bool isTrigger);
        void add(const Pair& pair, const Collision& hit);
        void remove(const Pair& pair);

        std::unordered_map<Pair, uint32_t, PairHash> m_counts;
        std::vector<std::vector<Pair>> m_pairsOfTouch;
        std::vector<Pair> m_lost;
        std::vector<TouchChange> m_changes;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_TOUCH_LIST_HPP

#ifndef VLX_ENGINE_PROBE_GRID_HPP
#define VLX_ENGINE_PROBE_GRID_HPP

#include "world_gaps.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace vlx::engine
{
    class ProbeGrid
    {
    public:
        void reset(const math::IVec3& count, float spacing);
        void follow(const math::Vec3& position, bool exactly);

        void markLooked(uint32_t slot, double time);
        void markRestored(uint32_t slot, const math::Vec3& position, double time);
        void markLit(uint32_t slot, double time);
        void markChanged(const math::AABB& area);
        void markPlaced(uint32_t slot);
        void markIncomplete(uint32_t slot);
        void finishIncomplete(const WorldGaps& gaps);
        bool move(uint32_t slot, const math::Vec3& offset);
        float relight(uint32_t slot, double time, float reactionSpeed);

        bool hasLooked(uint32_t slot) const;
        bool hasChanged(uint32_t slot) const;
        bool hasToMove(uint32_t slot) const;
        bool needsPlaceCheck(uint32_t slot) const;
        bool needsRelight(uint32_t slot) const;
        bool isReady(uint32_t slot) const;
        bool isIncomplete(uint32_t slot) const;
        bool hasSavedLight(uint32_t slot) const;
        bool hasSettled(uint32_t slot, double time) const;
        double getLookTime(uint32_t slot) const;
        double getRelightTime(uint32_t slot) const;

        std::optional<uint32_t> findSlot(const math::IVec3& cell) const;
        const math::IVec3& getCell(uint32_t slot) const;
        const math::Vec3& getOffset(uint32_t slot) const;
        math::Vec3 getPosition(uint32_t slot) const;
        math::Vec3 getLookPosition(uint32_t slot) const;
        float getFade(uint32_t slot, double time) const;

        const math::IVec3& getFirstCell() const;
        const math::IVec3& getCount() const;
        float getSpacing() const;
        uint32_t getSlotCount() const;
        math::AABB getBounds() const;
        uint32_t getLookedCount() const;
        uint32_t getReadyCount() const;

    private:
        static constexpr double k_never = -1.0;

        struct Slot
        {
            math::IVec3 cell{0};
            math::Vec3 offset{0.0f};
            math::Vec3 nextOffset{0.0f};
            double lookTime{k_never};
            double relightTime{k_never};
            double readyTime{k_never};
            uint32_t moves{0};
            bool hasNewPictures{false};
            bool hasChanged{false};
            bool needsPlaceCheck{true};
            bool isPlaced{false};
            bool hasSavedLight{false};
            bool isIncomplete{false};
            bool fadesIn{true};
        };

        void assignCells(bool fadeIn);
        static void markReady(Slot& slot, double time);
        static void lookAgain(Slot& slot);
        uint32_t getIndex(const math::IVec3& cell) const;

        math::IVec3 m_count{0};
        math::IVec3 m_center{0};
        math::IVec3 m_firstCell{0};
        float m_spacing{1.0f};
        bool m_placed{false};
        std::vector<Slot> m_slots;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_GRID_HPP

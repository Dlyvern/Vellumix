#ifndef VLX_ENGINE_PROBE_GRID_HPP
#define VLX_ENGINE_PROBE_GRID_HPP

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <vector>

namespace vlx::engine
{
    class ProbeGrid
    {
    public:
        void reset(const math::IVec3& count, float spacing);
        void follow(const math::Vec3& position);

        void markLooked(uint32_t slot, double time);
        void markChanged(const math::AABB& area);
        float relight(uint32_t slot, double time, float reactionSpeed);

        bool hasLooked(uint32_t slot) const;
        bool hasChanged(uint32_t slot) const;
        bool needsRelight(uint32_t slot) const;
        double getLookTime(uint32_t slot) const;
        double getRelightTime(uint32_t slot) const;

        const math::IVec3& getCell(uint32_t slot) const;
        math::Vec3 getPosition(uint32_t slot) const;
        float getFade(uint32_t slot, double time) const;

        const math::IVec3& getFirstCell() const;
        const math::IVec3& getCount() const;
        float getSpacing() const;
        uint32_t getSlotCount() const;
        uint32_t getReadyCount() const;

    private:
        static constexpr double k_never = -1.0;

        struct Slot
        {
            math::IVec3 cell{0};
            double lookTime{k_never};
            double relightTime{k_never};
            double readyTime{k_never};
            bool hasNewPictures{false};
            bool hasChanged{false};
        };

        void assignCells();
        Slot& getSlot(const math::IVec3& cell);

        math::IVec3 m_count{0};
        math::IVec3 m_center{0};
        math::IVec3 m_firstCell{0};
        float m_spacing{1.0f};
        bool m_placed{false};
        std::vector<Slot> m_slots;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_GRID_HPP

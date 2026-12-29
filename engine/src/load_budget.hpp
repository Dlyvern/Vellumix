#ifndef VLX_ENGINE_LOAD_BUDGET_HPP
#define VLX_ENGINE_LOAD_BUDGET_HPP

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>

namespace vlx::engine
{
    class LoadBudget
    {
    public:
        static LoadBudget unlimited()
        {
            return {};
        }

        static LoadBudget ofOneFrame(uint64_t uploadRoom)
        {
            constexpr std::chrono::milliseconds k_time{4};
            constexpr uint64_t k_bytes = 16 * 1024 * 1024;

            LoadBudget budget;
            budget.m_deadline = Clock::now() + k_time;
            budget.m_bytes = std::min(k_bytes, uploadRoom);
            return budget;
        }

        void spend(uint64_t bytes)
        {
            m_bytes -= std::min(bytes, m_bytes);
        }

        uint64_t getNextPart() const
        {
            constexpr uint64_t k_part = 4 * 1024 * 1024;

            return isUnlimited() ? UINT64_MAX : std::min(k_part, m_bytes);
        }

        bool isUnlimited() const
        {
            return !m_deadline;
        }

        bool isSpent() const
        {
            return m_deadline && (m_bytes == 0 || Clock::now() >= *m_deadline);
        }

    private:
        using Clock = std::chrono::steady_clock;

        LoadBudget() = default;

        std::optional<Clock::time_point> m_deadline;
        uint64_t m_bytes{UINT64_MAX};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_LOAD_BUDGET_HPP

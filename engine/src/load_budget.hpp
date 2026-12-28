#ifndef VLX_ENGINE_LOAD_BUDGET_HPP
#define VLX_ENGINE_LOAD_BUDGET_HPP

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

        static LoadBudget ofOneFrame()
        {
            constexpr std::chrono::milliseconds k_time{4};

            LoadBudget budget;
            budget.m_deadline = Clock::now() + k_time;
            return budget;
        }

        void spend(uint64_t bytes)
        {
            m_spentBytes += bytes;
        }

        bool isUnlimited() const
        {
            return !m_deadline;
        }

        bool isSpent() const
        {
            constexpr uint64_t k_bytes = 16 * 1024 * 1024;

            return m_deadline && (m_spentBytes >= k_bytes || Clock::now() >= *m_deadline);
        }

    private:
        using Clock = std::chrono::steady_clock;

        LoadBudget() = default;

        std::optional<Clock::time_point> m_deadline;
        uint64_t m_spentBytes{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_LOAD_BUDGET_HPP

#ifndef VLX_EDITOR_FRAME_TIMER_HPP
#define VLX_EDITOR_FRAME_TIMER_HPP

#include <array>
#include <chrono>
#include <cstdint>

namespace vlx::editor
{
    class FrameTimer
    {
    public:
        static constexpr uint32_t k_capacity = 600;
        static constexpr float k_hitchWindowSeconds = 10.0f;

        struct Summary
        {
            float p50{0.0f};
            float p95{0.0f};
            float p99{0.0f};
            float max{0.0f};
            float hitchThreshold{0.0f};
            uint32_t hitches{0};
        };

        void tick(bool record);
        void refresh();
        void reset();

        const Summary& getSummary() const;
        uint32_t getCount() const;
        float getSample(uint32_t age) const;

    private:
        using Clock = std::chrono::steady_clock;

        std::array<float, k_capacity> m_samples{};
        std::array<float, k_capacity> m_sorted{};
        uint32_t m_head{0};
        uint32_t m_count{0};

        Summary m_summary;
        Clock::time_point m_last;
        bool m_started{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_FRAME_TIMER_HPP

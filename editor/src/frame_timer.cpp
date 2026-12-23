#include "frame_timer.hpp"

#include <algorithm>

namespace vlx::editor
{
    namespace
    {
        constexpr float k_maxSampleMs = 1000.0f;
        constexpr float k_minHitchMarginMs = 8.0f;

        float percentile(const float* sorted, uint32_t count, float fraction)
        {
            const auto index = static_cast<uint32_t>(fraction * static_cast<float>(count - 1) + 0.5f);
            return sorted[std::min(index, count - 1)];
        }
    }

    void FrameTimer::tick(bool record)
    {
        const auto now = Clock::now();

        if(m_started && record)
        {
            const float ms = std::chrono::duration<float, std::milli>(now - m_last).count();

            if(ms < k_maxSampleMs)
            {
                m_samples[m_head] = ms;
                m_head = (m_head + 1) % k_capacity;
                m_count = std::min(m_count + 1, k_capacity);
            }
        }

        m_last = now;
        m_started = true;
    }

    void FrameTimer::refresh()
    {
        if(m_count == 0)
        {
            m_summary = {};
            return;
        }

        for(uint32_t age = 0; age < m_count; ++age)
            m_sorted[age] = getSample(age);

        std::sort(m_sorted.begin(), m_sorted.begin() + m_count);

        m_summary.p50 = percentile(m_sorted.data(), m_count, 0.50f);
        m_summary.p95 = percentile(m_sorted.data(), m_count, 0.95f);
        m_summary.p99 = percentile(m_sorted.data(), m_count, 0.99f);
        m_summary.max = m_sorted[m_count - 1];
        m_summary.hitchThreshold = std::max(m_summary.p50 * 2.0f, m_summary.p50 + k_minHitchMarginMs);

        m_summary.hitches = 0;
        float elapsedMs = 0.0f;

        for(uint32_t age = 0; age < m_count && elapsedMs < k_hitchWindowSeconds * 1000.0f; ++age)
        {
            const float sample = getSample(age);
            elapsedMs += sample;

            if(sample > m_summary.hitchThreshold)
                ++m_summary.hitches;
        }
    }

    void FrameTimer::reset()
    {
        m_head = 0;
        m_count = 0;
        m_summary = {};
    }

    const FrameTimer::Summary& FrameTimer::getSummary() const
    {
        return m_summary;
    }

    uint32_t FrameTimer::getCount() const
    {
        return m_count;
    }

    float FrameTimer::getSample(uint32_t age) const
    {
        if(age >= m_count)
            return 0.0f;

        return m_samples[(m_head + k_capacity - 1 - age) % k_capacity];
    }

} //namespace vlx::editor

#ifndef VLX_EDITOR_ZONE_AVERAGER_HPP
#define VLX_EDITOR_ZONE_AVERAGER_HPP

#include <algorithm>
#include <cstdint>
#include <vector>

namespace vlx::editor
{
    template<typename Zone>
    class ZoneAverager
    {
    public:
        void add(float frameMs, const std::vector<Zone>& zones)
        {
            const bool sameZones = m_samples > 0 && m_sums.size() == zones.size() &&
                std::equal(m_sums.begin(), m_sums.end(), zones.begin(),
                    [](const Zone& a, const Zone& b) { return a.name == b.name && a.depth == b.depth; });

            if(!sameZones)
            {
                m_sums = zones;
                m_frameSum = frameMs;
                m_samples = 1;
                return;
            }

            for(size_t i = 0; i < m_sums.size(); ++i)
                m_sums[i].ms += zones[i].ms;

            m_frameSum += frameMs;
            ++m_samples;
        }

        void resolve()
        {
            if(m_samples == 0)
                return;

            const float samples = static_cast<float>(m_samples);

            m_frameMs = m_frameSum / samples;
            m_zones = m_sums;

            for(Zone& zone : m_zones)
                zone.ms /= samples;

            m_samples = 0;
        }

        float getFrameMs() const
        {
            return m_frameMs;
        }

        const std::vector<Zone>& getZones() const
        {
            return m_zones;
        }

    private:
        std::vector<Zone> m_sums;
        float m_frameSum{0.0f};
        uint32_t m_samples{0};

        float m_frameMs{0.0f};
        std::vector<Zone> m_zones;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_ZONE_AVERAGER_HPP

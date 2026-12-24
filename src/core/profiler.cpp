#include "vellumix/core/profiler.hpp"

#include "vellumix/core/log.hpp"

namespace vlx::core
{
    namespace
    {
        float toMs(std::chrono::steady_clock::duration duration)
        {
            return std::chrono::duration<float, std::milli>(duration).count();
        }
    }

    void CpuProfiler::beginFrame()
    {
        if(m_inFrame)
            endFrame();

        m_zoneCount = 0;
        m_stack.clear();
        m_frameStart = Clock::now();
        m_inFrame = true;
    }

    void CpuProfiler::endFrame()
    {
        if(!m_inFrame)
            return;

        if(!m_stack.empty())
        {
            VLX_WARN("{} CPU zone(s) were not ended before endFrame", m_stack.size());

            while(!m_stack.empty())
                endZone();
        }

        m_lastFrameMs = toMs(Clock::now() - m_frameStart);
        m_lastFrame.resize(m_zoneCount);

        for(uint32_t i = 0; i < m_zoneCount; ++i)
        {
            const ZoneRecord& zone = m_zones[i];
            CpuZoneStats& stats = m_lastFrame[i];

            stats.name = zone.name;
            stats.depth = zone.depth;
            stats.ms = toMs(zone.end - zone.start);
        }

        m_inFrame = false;
    }

    void CpuProfiler::beginZone(std::string_view name)
    {
        if(!m_enabled || !m_inFrame)
        {
            m_stack.push_back(k_skippedZone);
            return;
        }

        if(m_zoneCount >= k_maxZones)
        {
            if(!m_overflowReported)
            {
                VLX_WARN("Too many CPU zones in one frame (max {}), extra zones are skipped", k_maxZones);
                m_overflowReported = true;
            }

            m_stack.push_back(k_skippedZone);
            return;
        }

        if(m_zoneCount == m_zones.size())
            m_zones.emplace_back();

        ZoneRecord& zone = m_zones[m_zoneCount];
        zone.name.assign(name);
        zone.depth = static_cast<uint32_t>(m_stack.size());
        zone.start = Clock::now();
        zone.end = zone.start;

        m_stack.push_back(m_zoneCount++);
    }

    void CpuProfiler::endZone()
    {
        if(m_stack.empty())
        {
            VLX_ERROR("endZone without beginZone");
            return;
        }

        const uint32_t index = m_stack.back();
        m_stack.pop_back();

        if(index == k_skippedZone)
            return;

        m_zones[index].end = Clock::now();
    }

    const std::vector<CpuZoneStats>& CpuProfiler::getLastFrame() const
    {
        return m_lastFrame;
    }

    float CpuProfiler::getLastFrameMs() const
    {
        return m_lastFrameMs;
    }

    void CpuProfiler::setEnabled(bool enabled)
    {
        m_enabled = enabled;
    }

    bool CpuProfiler::isEnabled() const
    {
        return m_enabled;
    }

    CpuZone::CpuZone(CpuProfiler& profiler, std::string_view name) : m_profiler(&profiler)
    {
        m_profiler->beginZone(name);
    }

    CpuZone::CpuZone(CpuProfiler* profiler, std::string_view name) : m_profiler(profiler)
    {
        if(m_profiler)
            m_profiler->beginZone(name);
    }

    CpuZone::~CpuZone()
    {
        if(m_profiler)
            m_profiler->endZone();
    }

} //namespace vlx::core

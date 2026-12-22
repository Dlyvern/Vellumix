#ifndef VLX_CORE_PROFILER_HPP
#define VLX_CORE_PROFILER_HPP

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::core
{
    struct CpuZoneStats
    {
        std::string name;
        float ms{0.0f};
        uint32_t depth{0};
    };

    class CpuProfiler
    {
    public:
        static constexpr uint32_t k_maxZones = 256;

        void beginFrame();
        void endFrame();

        void beginZone(std::string_view name);
        void endZone();

        const std::vector<CpuZoneStats>& getLastFrame() const;
        float getLastFrameMs() const;

        void setEnabled(bool enabled);
        bool isEnabled() const;

    private:
        using Clock = std::chrono::steady_clock;

        static constexpr uint32_t k_skippedZone = ~0u;

        struct ZoneRecord
        {
            std::string name;
            uint32_t depth{0};
            Clock::time_point start;
            Clock::time_point end;
        };

        std::vector<ZoneRecord> m_zones;
        uint32_t m_zoneCount{0};
        std::vector<uint32_t> m_stack;

        std::vector<CpuZoneStats> m_lastFrame;
        float m_lastFrameMs{0.0f};

        Clock::time_point m_frameStart;
        bool m_inFrame{false};
        bool m_enabled{true};
        bool m_overflowReported{false};
    };

    class CpuZone
    {
    public:
        CpuZone(CpuProfiler& profiler, std::string_view name);
        CpuZone(CpuProfiler* profiler, std::string_view name);
        ~CpuZone();
        CpuZone(const CpuZone&) = delete;
        CpuZone& operator=(const CpuZone&) = delete;

    private:
        CpuProfiler* m_profiler{nullptr};
    };

} //namespace vlx::core

#endif //VLX_CORE_PROFILER_HPP

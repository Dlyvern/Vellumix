#ifndef VLX_ENGINE_LIGHT_CLUSTERS_HPP
#define VLX_ENGINE_LIGHT_CLUSTERS_HPP

#include "engine/camera.hpp"

#include "vellumix/math/math.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace vlx::engine
{
    struct LightBounds
    {
        math::Vec3 position{0.0f};
        float radius{0.0f};
    };

    struct LightCluster
    {
        uint32_t firstIndex{0};
        uint32_t count{0};
    };

    class LightClusters
    {
    public:
        static constexpr uint32_t k_countX = 16;
        static constexpr uint32_t k_countY = 9;
        static constexpr uint32_t k_countZ = 24;
        static constexpr uint32_t k_maxLightIndices = 256 * 1024;

        void build(const Camera& camera, std::span<const LightBounds> lights);
        void buildUnculled(const Camera& camera, uint32_t lightCount);

        std::span<const LightCluster> getClusters() const;
        std::span<const uint32_t> getLightIndices() const;

        float getSliceScale() const;
        float getSliceBias() const;

    private:
        struct Range
        {
            float min{0.0f};
            float max{0.0f};
        };

        struct Entry
        {
            uint32_t cluster{0};
            uint32_t light{0};
        };

        void updateGrid(const Camera& camera);
        void assignLight(uint32_t light, const math::Vec3& viewPosition, float radius);
        void writeIndices();

        std::vector<Range> m_columns;
        std::vector<Range> m_rows;
        std::vector<Range> m_slices;
        float m_sliceScale{0.0f};
        float m_sliceBias{0.0f};

        std::vector<Entry> m_entries;
        std::vector<LightCluster> m_clusters;
        std::vector<uint32_t> m_written;
        std::vector<uint32_t> m_lightIndices;
        bool m_warnedFull{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_LIGHT_CLUSTERS_HPP

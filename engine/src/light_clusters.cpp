#include "light_clusters.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace vlx::engine
{
    namespace
    {
        constexpr uint32_t k_clusterCount = LightClusters::k_countX * LightClusters::k_countY * LightClusters::k_countZ;
        constexpr float k_firstSliceDepth = 1.0f;
        constexpr float k_radiusMargin = 1.001f;

        float distanceTo(float value, float min, float max)
        {
            return std::max({min - value, value - max, 0.0f});
        }
    } //namespace

    void LightClusters::build(const Camera& camera, std::span<const LightBounds> lights)
    {
        updateGrid(camera);
        m_entries.clear();

        for(uint32_t i = 0; i < lights.size(); ++i)
        {
            const math::Vec3 offset = lights[i].position - camera.getPosition();
            const math::Vec3 viewPosition{math::dot(offset, camera.getRight()), math::dot(offset, camera.getUp()), math::dot(offset, camera.getForward())};

            assignLight(i, viewPosition, lights[i].radius * k_radiusMargin);
        }

        writeIndices();
    }

    void LightClusters::buildUnculled(const Camera& camera, uint32_t lightCount)
    {
        updateGrid(camera);

        const uint32_t count = std::min(lightCount, k_maxLightIndices);

        m_clusters.assign(k_clusterCount, {0, count});
        m_lightIndices.resize(count);
        std::iota(m_lightIndices.begin(), m_lightIndices.end(), 0u);
    }

    std::span<const LightCluster> LightClusters::getClusters() const
    {
        return m_clusters;
    }

    std::span<const uint32_t> LightClusters::getLightIndices() const
    {
        return m_lightIndices;
    }

    float LightClusters::getSliceScale() const
    {
        return m_sliceScale;
    }

    float LightClusters::getSliceBias() const
    {
        return m_sliceBias;
    }

    void LightClusters::updateGrid(const Camera& camera)
    {
        const bool orthographic = camera.getProjectionMode() == Camera::ProjectionMode::Orthographic;
        const float halfHeight = orthographic ? camera.getOrthographicSize() * 0.5f : std::tan(math::radians(camera.getFOV()) * 0.5f);
        const float halfWidth = halfHeight * camera.getAspect();

        const float firstDepth = std::max(camera.getNear(), k_firstSliceDepth);
        const float lastDepth = std::max(camera.getFar(), firstDepth * 2.0f);
        const float ratio = lastDepth / firstDepth;

        m_sliceScale = static_cast<float>(k_countZ - 1) / std::log2(ratio);
        m_sliceBias = 1.0f - std::log2(firstDepth) * m_sliceScale;

        m_columns.resize(k_countX * k_countZ);
        m_rows.resize(k_countY * k_countZ);
        m_slices.resize(k_countZ);

        for(uint32_t z = 0; z < k_countZ; ++z)
        {
            const auto getDepth = [&](uint32_t boundary)
            {
                return boundary == 0 ? 0.0f : firstDepth * std::pow(ratio, static_cast<float>(boundary - 1) / static_cast<float>(k_countZ - 1));
            };

            const Range slice{getDepth(z), getDepth(z + 1)};
            const float nearScale = orthographic ? 1.0f : slice.min;
            const float farScale = orthographic ? 1.0f : slice.max;

            m_slices[z] = slice;

            for(uint32_t x = 0; x < k_countX; ++x)
            {
                const float left = (2.0f * static_cast<float>(x) / static_cast<float>(k_countX) - 1.0f) * halfWidth;
                const float right = (2.0f * static_cast<float>(x + 1) / static_cast<float>(k_countX) - 1.0f) * halfWidth;

                m_columns[z * k_countX + x] = {std::min(left * nearScale, left * farScale), std::max(right * nearScale, right * farScale)};
            }

            for(uint32_t y = 0; y < k_countY; ++y)
            {
                const float top = (1.0f - 2.0f * static_cast<float>(y) / static_cast<float>(k_countY)) * halfHeight;
                const float bottom = (1.0f - 2.0f * static_cast<float>(y + 1) / static_cast<float>(k_countY)) * halfHeight;

                m_rows[z * k_countY + y] = {std::min(bottom * nearScale, bottom * farScale), std::max(top * nearScale, top * farScale)};
            }
        }
    }

    void LightClusters::assignLight(uint32_t light, const math::Vec3& viewPosition, float radius)
    {
        const float radiusSquared = radius * radius;

        for(uint32_t z = 0; z < k_countZ; ++z)
        {
            const float dz = distanceTo(viewPosition.z, m_slices[z].min, m_slices[z].max);

            if(dz * dz > radiusSquared)
                continue;

            for(uint32_t y = 0; y < k_countY; ++y)
            {
                const Range& row = m_rows[z * k_countY + y];
                const float dy = distanceTo(viewPosition.y, row.min, row.max);
                const float distanceYZ = dz * dz + dy * dy;

                if(distanceYZ > radiusSquared)
                    continue;

                for(uint32_t x = 0; x < k_countX; ++x)
                {
                    const Range& column = m_columns[z * k_countX + x];
                    const float dx = distanceTo(viewPosition.x, column.min, column.max);

                    if(distanceYZ + dx * dx <= radiusSquared)
                        m_entries.push_back({(z * k_countY + y) * k_countX + x, light});
                }
            }
        }
    }

    void LightClusters::writeIndices()
    {
        m_clusters.assign(k_clusterCount, {});

        for(const Entry& entry : m_entries)
            ++m_clusters[entry.cluster].count;

        uint32_t total = 0;

        for(LightCluster& cluster : m_clusters)
        {
            cluster.firstIndex = total;
            cluster.count = std::min(cluster.count, k_maxLightIndices - total);
            total += cluster.count;
        }

        if(total < m_entries.size() && !m_warnedFull)
        {
            VLX_WARN("Too many overlapping lights: {} of {} cluster entries fit, distant lights are dropped", total, m_entries.size());
            m_warnedFull = true;
        }

        m_lightIndices.resize(total);

        m_written.assign(k_clusterCount, 0);

        for(const Entry& entry : m_entries)
        {
            const LightCluster& cluster = m_clusters[entry.cluster];

            if(m_written[entry.cluster] < cluster.count)
                m_lightIndices[cluster.firstIndex + m_written[entry.cluster]++] = entry.light;
        }
    }
} //namespace vlx::engine

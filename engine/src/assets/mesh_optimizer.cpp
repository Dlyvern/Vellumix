#include "assets/mesh_optimizer.hpp"

#include "vellumix/math/math.hpp"

#include <meshoptimizer.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <iterator>

namespace vlx::engine::assets
{
    MeshOptimizer::MeshOptimizer(MeshData& mesh) : m_mesh(mesh)
    {

    }

    void MeshOptimizer::addLevels(std::span<const uint32_t> fixedVertices)
    {
        if(m_mesh.indices.empty())
            return;

        const std::vector<unsigned char> vertexFlags = makeVertexFlags(fixedVertices);

        for(MeshPart& part : m_mesh.parts)
            addLevels(part, vertexFlags);
    }

    void MeshOptimizer::addLevels(MeshPart& part, const std::vector<unsigned char>& vertexFlags)
    {
        static_assert(offsetof(MeshVertex, uv) == offsetof(MeshVertex, normal) + sizeof(math::Vec3), "The simplifier reads normal and uv as five floats in a row");

        constexpr size_t k_maxLevels = 8;
        constexpr double k_maxKeptTriangles = 0.85;
        constexpr unsigned int k_options = meshopt_SimplifyErrorAbsolute | meshopt_SimplifyErrorClamped | meshopt_SimplifySparse | meshopt_SimplifyPrune | meshopt_SimplifyPermissive;

        const MeshVertex& firstVertex = m_mesh.vertices.front();
        const auto firstIndex = m_mesh.indices.begin() + part.indexOffset;
        const std::array<float, 5> weights = getAttributeWeights(part);

        std::vector<uint32_t> previous(firstIndex, firstIndex + part.indexCount);
        std::vector<uint32_t> simplified(part.indexCount);
        float error = 0.0f;

        while(part.levels.size() < k_maxLevels)
        {
            const size_t targetCount = previous.size() / 6 * 3;

            if(targetCount == 0)
                return;

            float addedError = 0.0f;
            const size_t count = meshopt_simplifyWithAttributes(simplified.data(), previous.data(), previous.size(),
                &firstVertex.position.x, m_mesh.vertices.size(), sizeof(MeshVertex),
                &firstVertex.normal.x, sizeof(MeshVertex), weights.data(), weights.size(),
                vertexFlags.data(), targetCount, FLT_MAX, k_options, &addedError);

            if(count == 0 || static_cast<double>(count) > static_cast<double>(previous.size()) * k_maxKeptTriangles)
                return;

            error += addedError;
            previous.assign(simplified.begin(), simplified.begin() + static_cast<ptrdiff_t>(count));

            part.levels.push_back({static_cast<uint32_t>(m_mesh.indices.size()), static_cast<uint32_t>(count), error});
            m_mesh.indices.insert(m_mesh.indices.end(), previous.begin(), previous.end());
        }
    }

    void MeshOptimizer::reorder()
    {
        if(m_mesh.indices.empty())
            return;

        m_mesh.groups.clear();

        for(MeshPart& part : m_mesh.parts)
        {
            part.groups = splitIntoGroups(part.indexOffset, part.indexCount);

            for(MeshLevel& level : part.levels)
                level.groups = splitIntoGroups(level.indexOffset, level.indexCount);
        }

        const size_t used = meshopt_optimizeVertexFetch(m_mesh.vertices.data(), m_mesh.indices.data(), m_mesh.indices.size(), m_mesh.vertices.data(), m_mesh.vertices.size(), sizeof(MeshVertex));
        m_mesh.vertices.resize(used);
    }

    GroupRange MeshOptimizer::splitIntoGroups(uint32_t indexOffset, uint32_t indexCount)
    {
        constexpr size_t k_maxVertices = 255;
        constexpr size_t k_maxTriangles = 512;
        constexpr float k_facingWeight = 0.25f;
        constexpr float k_radiusMargin = 1.0001f;

        GroupRange range{static_cast<uint32_t>(m_mesh.groups.size()), 0};

        if(indexCount == 0)
            return range;

        uint32_t* indices = m_mesh.indices.data() + indexOffset;
        const float* positions = &m_mesh.vertices.front().position.x;
        const size_t vertexCount = m_mesh.vertices.size();

        std::vector<meshopt_Meshlet> meshlets(meshopt_buildMeshletsBound(indexCount, k_maxVertices, k_maxTriangles));
        std::vector<unsigned int> groupVertices(indexCount);
        std::vector<unsigned char> corners(indexCount);

        meshlets.resize(meshopt_buildMeshlets(meshlets.data(), groupVertices.data(), corners.data(), indices, indexCount,
            positions, vertexCount, sizeof(MeshVertex), k_maxVertices, k_maxTriangles, k_facingWeight));

        std::vector<uint32_t> ordered;
        uint32_t written = 0;

        for(const meshopt_Meshlet& meshlet : meshlets)
        {
            const unsigned int* vertices = groupVertices.data() + meshlet.vertex_offset;
            const unsigned char* triangles = corners.data() + meshlet.triangle_offset;
            const meshopt_Bounds bounds = meshopt_computeMeshletBounds(vertices, triangles, meshlet.triangle_count, positions, vertexCount, sizeof(MeshVertex));

            ordered.assign(triangles, triangles + size_t(meshlet.triangle_count) * 3);
            meshopt_optimizeVertexCache(ordered.data(), ordered.data(), ordered.size(), meshlet.vertex_count);

            TriangleGroup& group = m_mesh.groups.emplace_back();
            group.indexOffset = written;
            group.indexCount = static_cast<uint32_t>(ordered.size());
            group.center = {bounds.center[0], bounds.center[1], bounds.center[2]};
            group.radius = bounds.radius * k_radiusMargin;
            group.facing = {bounds.cone_axis_s8[0], bounds.cone_axis_s8[1], bounds.cone_axis_s8[2]};
            group.facingLimit = bounds.cone_cutoff_s8;

            for(const uint32_t corner : ordered)
                indices[written++] = vertices[corner];
        }

        range.count = static_cast<uint32_t>(meshlets.size());
        return range;
    }

    float MeshOptimizer::getKeptSurface() const
    {
        constexpr float k_pixelsTall = 64.0f;

        const float allowedError = getLargestExtent() / k_pixelsTall;
        double full = 0.0;
        double kept = 0.0;

        for(const MeshPart& part : m_mesh.parts)
        {
            const double surface = getSurface(part.indexOffset, part.indexCount);
            const auto tooCoarse = std::find_if(part.levels.begin(), part.levels.end(), [&](const MeshLevel& level) { return level.error > allowedError; });

            full += surface;
            kept += tooCoarse == part.levels.begin() ? surface : getSurface(std::prev(tooCoarse)->indexOffset, std::prev(tooCoarse)->indexCount);
        }

        return full > 0.0 ? static_cast<float>(kept / full) : 1.0f;
    }

    std::vector<unsigned char> MeshOptimizer::makeVertexFlags(std::span<const uint32_t> fixedVertices) const
    {
        const std::vector<MeshVertex>& vertices = m_mesh.vertices;

        std::vector<unsigned int> samePosition(vertices.size());
        meshopt_generatePositionRemap(samePosition.data(), &vertices.front().position.x, vertices.size(), sizeof(MeshVertex));

        std::vector<bool> isFixed(vertices.size(), false);

        for(const uint32_t vertex : fixedVertices)
            isFixed[samePosition[vertex]] = true;

        std::vector<unsigned char> flags(vertices.size(), 0);

        for(size_t i = 0; i < vertices.size(); ++i)
        {
            if(isFixed[samePosition[i]])
                flags[i] |= meshopt_SimplifyVertex_Lock;

            if(vertices[samePosition[i]].uv != vertices[i].uv)
                flags[i] |= meshopt_SimplifyVertex_Protect;
        }

        return flags;
    }

    std::array<float, 5> MeshOptimizer::getAttributeWeights(const MeshPart& part) const
    {
        constexpr float k_normalWeight = 0.5f;
        constexpr double k_maxTextureWeight = 100.0;

        std::array<float, 5> weights{k_normalWeight, k_normalWeight, k_normalWeight, 0.0f, 0.0f};

        if(part.indexCount == 0)
            return weights;

        math::Vec3 smallest = m_mesh.vertices[m_mesh.indices[part.indexOffset]].position;
        math::Vec3 largest = smallest;
        double textureSurface = 0.0;

        for(uint32_t i = part.indexOffset; i < part.indexOffset + part.indexCount; i += 3)
        {
            const std::array<const MeshVertex*, 3> corners{&m_mesh.vertices[m_mesh.indices[i]], &m_mesh.vertices[m_mesh.indices[i + 1]], &m_mesh.vertices[m_mesh.indices[i + 2]]};
            const math::Vec2 b = corners[1]->uv - corners[0]->uv;
            const math::Vec2 c = corners[2]->uv - corners[0]->uv;

            textureSurface += std::abs(b.x * c.y - b.y * c.x) * 0.5;

            for(const MeshVertex* corner : corners)
            {
                smallest = math::min(smallest, corner->position);
                largest = math::max(largest, corner->position);
            }
        }

        const math::Vec3 size = largest - smallest;
        const double extent = std::max({size.x, size.y, size.z});

        if(textureSurface > 0.0 && extent > 0.0)
        {
            const double textureSize = std::sqrt(getSurface(part.indexOffset, part.indexCount) / textureSurface);
            weights[3] = weights[4] = static_cast<float>(std::min(textureSize / extent, k_maxTextureWeight));
        }

        return weights;
    }

    float MeshOptimizer::getLargestExtent() const
    {
        if(m_mesh.vertices.empty())
            return 0.0f;

        math::Vec3 smallest = m_mesh.vertices.front().position;
        math::Vec3 largest = smallest;

        for(const MeshVertex& vertex : m_mesh.vertices)
        {
            smallest = math::min(smallest, vertex.position);
            largest = math::max(largest, vertex.position);
        }

        const math::Vec3 size = largest - smallest;
        return std::max({size.x, size.y, size.z});
    }

    double MeshOptimizer::getSurface(uint32_t indexOffset, uint32_t indexCount) const
    {
        double doubled = 0.0;

        for(uint32_t i = indexOffset; i < indexOffset + indexCount; i += 3)
        {
            const math::Vec3& a = m_mesh.vertices[m_mesh.indices[i]].position;
            const math::Vec3& b = m_mesh.vertices[m_mesh.indices[i + 1]].position;
            const math::Vec3& c = m_mesh.vertices[m_mesh.indices[i + 2]].position;

            doubled += math::length(math::cross(b - a, c - a));
        }

        return doubled * 0.5;
    }
} //namespace vlx::engine::assets

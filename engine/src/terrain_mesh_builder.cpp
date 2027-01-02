#include "terrain_mesh_builder.hpp"

#include "assets/mesh_packer.hpp"

#include "vellumix/math/math.hpp"

#include <meshoptimizer.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace vlx::engine
{
    TerrainMeshBuilder::TerrainMeshBuilder(const TerrainHeights& heights, float textureSize, core::ThreadPool& threadPool) : m_heights(heights), m_threadPool(threadPool), m_textureSize(textureSize), m_steps(heights.getStepsPerPiece()), m_bounds(heights.getBounds())
    {
        static_assert((TerrainHeights::k_largestPiece + 1) * (TerrainHeights::k_largestPiece + 1 + k_sideCount) <= 65536, "The corner numbers of a piece must fit into 16 bits");

        m_bounds.min.y -= k_skirtMargin;

        for(uint32_t step = 1; step <= TerrainHeights::k_coarsestStep; step *= 2)
            addLevel(step);
    }

    assets::PackedMesh TerrainMeshBuilder::build()
    {
        const uint32_t pieceCount = m_heights.getPiecesPerSide() * m_heights.getPiecesPerSide();

        assets::PackedMesh mesh;
        mesh.grid = assets::MeshPacker::makeGrid(m_bounds);
        mesh.hasShortIndices = true;
        mesh.indexWords = packIndices();
        mesh.vertices.resize(static_cast<size_t>(pieceCount) * getVertexCount());
        mesh.groups.resize(pieceCount * m_groups.size());
        mesh.parts.resize(pieceCount);

        m_threadPool.forEach(pieceCount, [this, &mesh](uint32_t piece) { fillPiece(piece, mesh); });

        mesh.bounds = *mesh.parts.front().bounds;

        for(const assets::MeshPart& part : mesh.parts)
            mesh.bounds = math::merge(mesh.bounds, *part.bounds);

        return mesh;
    }

    void TerrainMeshBuilder::addLevel(uint32_t step)
    {
        Level level;
        level.step = step;
        level.firstIndex = static_cast<uint32_t>(m_indices.size());
        level.groups.first = static_cast<uint32_t>(m_groups.size());

        addGround(level);
        addSkirts(level);

        level.indexCount = static_cast<uint32_t>(m_indices.size()) - level.firstIndex;
        level.groups.count = static_cast<uint32_t>(m_groups.size()) - level.groups.first;
        m_levels.push_back(level);
    }

    void TerrainMeshBuilder::addGround(const Level& level)
    {
        constexpr uint32_t k_stepsPerGroup = 16;

        const uint32_t groupSize = k_stepsPerGroup * level.step;

        for(uint32_t row = 0; row < m_steps; row += groupSize)
        {
            for(uint32_t column = 0; column < m_steps; column += groupSize)
            {
                for(uint32_t z = row; z < std::min(row + groupSize, m_steps); z += level.step)
                {
                    for(uint32_t x = column; x < std::min(column + groupSize, m_steps); x += level.step)
                    {
                        const uint32_t first = getGroundPoint(x, z);
                        const uint32_t right = getGroundPoint(x + level.step, z);
                        const uint32_t front = getGroundPoint(x, z + level.step);
                        const uint32_t opposite = getGroundPoint(x + level.step, z + level.step);

                        m_indices.insert(m_indices.end(), {first, opposite, right, first, front, opposite});
                    }
                }

                endGroup(level);
            }
        }
    }

    void TerrainMeshBuilder::addSkirts(const Level& level)
    {
        for(uint32_t side = 0; side < k_sideCount; ++side)
        {
            for(uint32_t place = 0; place < m_steps; place += level.step)
            {
                const uint32_t top = getEdgePoint(side, place);
                const uint32_t nextTop = getEdgePoint(side, place + level.step);
                const uint32_t bottom = getSkirtPoint(side, place);
                const uint32_t nextBottom = getSkirtPoint(side, place + level.step);

                m_indices.insert(m_indices.end(), {top, nextTop, nextBottom, top, nextBottom, bottom});
            }

            endGroup(level);
        }
    }

    void TerrainMeshBuilder::endGroup(const Level& level)
    {
        const bool isFirst = m_groups.size() == level.groups.first;
        const uint32_t offset = isFirst ? 0 : m_groups.back().indexOffset + m_groups.back().indexCount;
        const uint32_t end = static_cast<uint32_t>(m_indices.size()) - level.firstIndex;

        m_groups.push_back({level.firstIndex + offset, offset, end - offset});
    }

    std::vector<uint32_t> TerrainMeshBuilder::packIndices() const
    {
        std::vector<uint32_t> words(m_indices.size() / 2);

        for(size_t i = 0; i < words.size(); ++i)
            words[i] = m_indices[i * 2] | m_indices[i * 2 + 1] << 16;

        return words;
    }

    uint32_t TerrainMeshBuilder::getGroundPoint(uint32_t column, uint32_t row) const
    {
        return row * (m_steps + 1) + column;
    }

    uint32_t TerrainMeshBuilder::getEdgePoint(uint32_t side, uint32_t place) const
    {
        switch(side)
        {
            case 0: return getGroundPoint(place, 0);
            case 1: return getGroundPoint(m_steps, place);
            case 2: return getGroundPoint(m_steps - place, m_steps);
            default: return getGroundPoint(0, m_steps - place);
        }
    }

    uint32_t TerrainMeshBuilder::getSkirtPoint(uint32_t side, uint32_t place) const
    {
        return getGroundPoint(place, m_steps + 1 + side);
    }

    uint32_t TerrainMeshBuilder::getVertexCount() const
    {
        return getGroundPoint(0, m_steps + 1 + k_sideCount);
    }

    void TerrainMeshBuilder::fillPiece(uint32_t piece, assets::PackedMesh& mesh) const
    {
        std::vector<assets::MeshVertex> vertices = makeVertices(piece);
        const uint32_t firstGroup = piece * static_cast<uint32_t>(m_groups.size());

        assets::MeshPart& part = mesh.parts[piece];
        part.indexCount = m_levels.front().indexCount;
        part.materialIndex = 0;
        part.textureDensity = 1.0f / m_textureSize;
        part.groups = {firstGroup, m_levels.front().groups.count};
        part.vertexOffset = piece * getVertexCount();

        for(size_t i = 1; i < m_levels.size(); ++i)
        {
            const Level& level = m_levels[i];
            part.levels.push_back({level.firstIndex, level.indexCount, getError(vertices, level.step), {firstGroup + level.groups.first, level.groups.count}});
        }

        for(size_t i = 0; i < vertices.size(); ++i)
        {
            mesh.vertices[part.vertexOffset + i] = assets::MeshPacker::packVertex(mesh.grid, vertices[i]);
            vertices[i].position = assets::MeshPacker::snapPosition(mesh.grid, vertices[i].position);
        }

        math::AABB bounds{vertices.front().position, vertices.front().position};

        for(const assets::MeshVertex& vertex : vertices)
            bounds = {math::min(bounds.min, vertex.position), math::max(bounds.max, vertex.position)};

        part.bounds = bounds;

        for(size_t i = 0; i < m_groups.size(); ++i)
            mesh.groups[firstGroup + i] = makeGroup(m_groups[i], vertices);
    }

    std::vector<assets::MeshVertex> TerrainMeshBuilder::makeVertices(uint32_t piece) const
    {
        const uint32_t piecesPerSide = m_heights.getPiecesPerSide();
        const uint32_t pieceColumn = piece % piecesPerSide;
        const uint32_t pieceRow = piece / piecesPerSide;
        const std::array<bool, k_sideCount> hasNeighbour{pieceRow > 0, pieceColumn + 1 < piecesPerSide, pieceRow + 1 < piecesPerSide, pieceColumn > 0};

        std::vector<assets::MeshVertex> vertices;
        vertices.reserve(getVertexCount());

        for(uint32_t row = pieceRow * m_steps; row <= (pieceRow + 1) * m_steps; ++row)
        {
            for(uint32_t column = pieceColumn * m_steps; column <= (pieceColumn + 1) * m_steps; ++column)
                vertices.push_back({m_heights.getPosition(column, row), m_heights.getNormal(column, row), (m_heights.getPlace(column, row) - m_heights.getPlace(0, 0)) / m_textureSize});
        }

        for(uint32_t side = 0; side < k_sideCount; ++side)
        {
            const float depth = hasNeighbour[side] ? getSkirtDepth(vertices, side) : 0.0f;

            for(uint32_t place = 0; place <= m_steps; ++place)
            {
                assets::MeshVertex vertex = vertices[getEdgePoint(side, place)];
                vertex.position.y = std::max(vertex.position.y - depth, m_bounds.min.y);
                vertices.push_back(vertex);
            }
        }

        return vertices;
    }

    float TerrainMeshBuilder::getSkirtDepth(std::span<const assets::MeshVertex> vertices, uint32_t side) const
    {
        float widestGap = 0.0f;

        for(uint32_t place = 0; place <= m_steps; ++place)
        {
            const uint32_t point = getEdgePoint(side, place);
            float lowest = vertices[point].position.y;
            float highest = lowest;

            for(const Level& level : m_levels)
            {
                const float height = interpolate(vertices, point, level.step).position.y;
                lowest = std::min(lowest, height);
                highest = std::max(highest, height);
            }

            widestGap = std::max(widestGap, highest - lowest);
        }

        return widestGap + k_skirtMargin;
    }

    float TerrainMeshBuilder::getError(std::span<const assets::MeshVertex> vertices, uint32_t step) const
    {
        constexpr float k_lightWeight = 4.0f;

        const float size = m_heights.getSpacing() * static_cast<float>(step);
        float error = 0.0f;

        for(uint32_t point = 0; point < getGroundPoint(0, m_steps + 1); ++point)
        {
            const assets::MeshVertex simpler = interpolate(vertices, point, step);
            const float heightError = std::abs(simpler.position.y - vertices[point].position.y);
            const float lightError = math::length(simpler.normal - vertices[point].normal) * size * k_lightWeight;

            error = std::max({error, heightError, lightError});
        }

        return error;
    }

    assets::MeshVertex TerrainMeshBuilder::interpolate(std::span<const assets::MeshVertex> vertices, uint32_t point, uint32_t step) const
    {
        const uint32_t column = point % (m_steps + 1);
        const uint32_t row = point / (m_steps + 1);
        const uint32_t firstColumn = std::min(column / step * step, m_steps - step);
        const uint32_t firstRow = std::min(row / step * step, m_steps - step);

        const float across = static_cast<float>(column - firstColumn) / static_cast<float>(step);
        const float along = static_cast<float>(row - firstRow) / static_cast<float>(step);

        const assets::MeshVertex& first = vertices[getGroundPoint(firstColumn, firstRow)];
        const assets::MeshVertex& opposite = vertices[getGroundPoint(firstColumn + step, firstRow + step)];
        const assets::MeshVertex& middle = vertices[across > along ? getGroundPoint(firstColumn + step, firstRow) : getGroundPoint(firstColumn, firstRow + step)];

        const float firstShare = 1.0f - std::max(across, along);
        const float middleShare = std::abs(across - along);
        const float oppositeShare = std::min(across, along);

        assets::MeshVertex vertex;
        vertex.position = first.position * firstShare + middle.position * middleShare + opposite.position * oppositeShare;
        vertex.normal = math::normalize(first.normal * firstShare + middle.normal * middleShare + opposite.normal * oppositeShare);
        vertex.uv = first.uv * firstShare + middle.uv * middleShare + opposite.uv * oppositeShare;
        return vertex;
    }

    assets::TriangleGroup TerrainMeshBuilder::makeGroup(const Group& group, std::span<const assets::MeshVertex> vertices) const
    {
        constexpr float k_radiusMargin = 1.0001f;

        const meshopt_Bounds bounds = meshopt_computeClusterBounds(m_indices.data() + group.firstIndex, group.indexCount, &vertices.front().position.x, vertices.size(), sizeof(assets::MeshVertex));

        assets::TriangleGroup result;
        result.indexOffset = group.indexOffset;
        result.indexCount = group.indexCount;
        result.center = {bounds.center[0], bounds.center[1], bounds.center[2]};
        result.radius = bounds.radius * k_radiusMargin;
        result.facing = {bounds.cone_axis_s8[0], bounds.cone_axis_s8[1], bounds.cone_axis_s8[2]};
        result.facingLimit = bounds.cone_cutoff_s8;
        return result;
    }
} //namespace vlx::engine

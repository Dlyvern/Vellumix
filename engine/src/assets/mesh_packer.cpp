#include "assets/mesh_packer.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <utility>

namespace vlx::engine::assets
{
    namespace
    {
        constexpr uint32_t k_positionBits = 24;
        constexpr uint32_t k_normalBits = 12;
        constexpr float k_normalMiddle = 2047.0f;
        constexpr size_t k_maxShortVertices = 65536;
    } //namespace

    MeshPacker::MeshPacker(MeshData& mesh) : m_mesh(mesh), m_grid(makeGrid(getBounds()))
    {

    }

    void MeshPacker::snapPositions()
    {
        for(MeshVertex& vertex : m_mesh.vertices)
            vertex.position = snapPosition(m_grid, vertex.position);
    }

    math::Vec3 MeshPacker::snapPosition(const VertexGrid& grid, const math::Vec3& position)
    {
        const std::array<uint32_t, 3> steps = getSteps(grid, position);
        return grid.origin + math::Vec3(steps[0], steps[1], steps[2]) * grid.step;
    }

    PackedMesh MeshPacker::pack()
    {
        PackedMesh packed;
        packed.grid = m_grid;
        packed.bounds = getBounds();
        packed.hasShortIndices = m_mesh.vertices.size() <= k_maxShortVertices;
        packed.indexWords = packed.hasShortIndices ? packIndices() : std::move(m_mesh.indices);
        packed.vertices.reserve(m_mesh.vertices.size());

        for(const MeshVertex& vertex : m_mesh.vertices)
            packed.vertices.push_back(packVertex(m_grid, vertex));

        packed.name = std::move(m_mesh.name);
        packed.groups = std::move(m_mesh.groups);
        packed.parts = std::move(m_mesh.parts);
        return packed;
    }

    PackedVertex MeshPacker::packVertex(const VertexGrid& grid, const MeshVertex& vertex)
    {
        constexpr uint32_t k_byte = 0xFF;

        PackedVertex packed;
        packed.positionAndNormal = getSteps(grid, vertex.position);
        packed.uv = vertex.uv;

        const uint32_t normal = packNormal(vertex.normal);

        for(uint32_t i = 0; i < 3; ++i)
            packed.positionAndNormal[i] |= (normal >> (i * 8) & k_byte) << k_positionBits;

        return packed;
    }

    MeshVertex MeshPacker::unpackVertex(const PackedMesh& mesh, uint32_t vertex)
    {
        constexpr uint32_t k_positionMask = (1u << k_positionBits) - 1;
        constexpr uint32_t k_normalMask = (1u << k_normalBits) - 1;

        const PackedVertex& packed = mesh.vertices[vertex];
        math::Vec3 steps(0.0f);
        uint32_t normal = 0;

        for(int i = 0; i < 3; ++i)
        {
            steps[i] = static_cast<float>(packed.positionAndNormal[i] & k_positionMask);
            normal |= packed.positionAndNormal[i] >> k_positionBits << (i * 8);
        }

        return {mesh.grid.origin + steps * mesh.grid.step, unpackNormal(static_cast<float>(normal & k_normalMask), static_cast<float>(normal >> k_normalBits)), packed.uv};
    }

    uint32_t MeshPacker::unpackIndex(const PackedMesh& mesh, uint32_t index)
    {
        constexpr uint32_t k_shortMask = 0xFFFF;
        return mesh.hasShortIndices ? mesh.indexWords[index / 2] >> (index % 2 * 16) & k_shortMask : mesh.indexWords[index];
    }

    VertexGrid MeshPacker::makeGrid(const math::AABB& bounds)
    {
        constexpr double k_smallestExtent = 1e-6;
        constexpr double k_maxSteps = (1u << k_positionBits) - 2;

        double extent = k_smallestExtent;

        for(int axis = 0; axis < 3; ++axis)
            extent = std::max(extent, static_cast<double>(bounds.max[axis]) - bounds.min[axis]);

        int exponent = 0;
        std::frexp(extent / k_maxSteps, &exponent);

        VertexGrid grid;
        grid.step = std::ldexp(1.0f, exponent);

        for(int axis = 0; axis < 3; ++axis)
            grid.origin[axis] = static_cast<float>(std::floor(static_cast<double>(bounds.min[axis]) / grid.step) * grid.step);

        return grid;
    }

    uint32_t MeshPacker::packNormal(const math::Vec3& normal)
    {
        const float sum = std::abs(normal.x) + std::abs(normal.y) + std::abs(normal.z);
        float x = sum > 0.0f ? normal.x / sum : 0.0f;
        float z = sum > 0.0f ? normal.z / sum : 0.0f;

        if(normal.y < 0.0f)
        {
            const float foldedX = std::copysign(1.0f - std::abs(z), x);
            z = std::copysign(1.0f - std::abs(x), z);
            x = foldedX;
        }

        const math::Vec3 wanted = sum > 0.0f ? math::normalize(normal) : math::Vec3(0.0f, 1.0f, 0.0f);
        const float lowX = std::floor(x * k_normalMiddle + k_normalMiddle);
        const float lowZ = std::floor(z * k_normalMiddle + k_normalMiddle);

        uint32_t best = 0;
        float smallestError = FLT_MAX;

        for(const float candidateX : {lowX, std::min(lowX + 1.0f, 2.0f * k_normalMiddle)})
        {
            for(const float candidateZ : {lowZ, std::min(lowZ + 1.0f, 2.0f * k_normalMiddle)})
            {
                const math::Vec3 difference = unpackNormal(candidateX, candidateZ) - wanted;
                const float error = math::dot(difference, difference);

                if(error < smallestError)
                {
                    smallestError = error;
                    best = static_cast<uint32_t>(candidateX) | static_cast<uint32_t>(candidateZ) << k_normalBits;
                }
            }
        }

        return best;
    }

    math::Vec3 MeshPacker::unpackNormal(float x, float z)
    {
        x = x / k_normalMiddle - 1.0f;
        z = z / k_normalMiddle - 1.0f;

        const float y = 1.0f - std::abs(x) - std::abs(z);
        const float fold = std::max(-y, 0.0f);

        return math::normalize(math::Vec3(x + (x >= 0.0f ? -fold : fold), y, z + (z >= 0.0f ? -fold : fold)));
    }

    math::AABB MeshPacker::getBounds() const
    {
        if(m_mesh.vertices.empty())
            return {};

        math::AABB bounds{m_mesh.vertices.front().position, m_mesh.vertices.front().position};

        for(const MeshVertex& vertex : m_mesh.vertices)
        {
            bounds.min = math::min(bounds.min, vertex.position);
            bounds.max = math::max(bounds.max, vertex.position);
        }

        return bounds;
    }

    std::array<uint32_t, 3> MeshPacker::getSteps(const VertexGrid& grid, const math::Vec3& position)
    {
        std::array<uint32_t, 3> steps{};

        for(int axis = 0; axis < 3; ++axis)
            steps[axis] = static_cast<uint32_t>(std::round((static_cast<double>(position[axis]) - grid.origin[axis]) / grid.step));

        return steps;
    }

    std::vector<uint32_t> MeshPacker::packIndices() const
    {
        std::vector<uint32_t> words((m_mesh.indices.size() + 1) / 2, 0);

        for(size_t i = 0; i < m_mesh.indices.size(); ++i)
            words[i / 2] |= m_mesh.indices[i] << (i % 2 * 16);

        return words;
    }
} //namespace vlx::engine::assets

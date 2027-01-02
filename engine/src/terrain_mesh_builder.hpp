#ifndef VLX_ENGINE_TERRAIN_MESH_BUILDER_HPP
#define VLX_ENGINE_TERRAIN_MESH_BUILDER_HPP

#include "terrain_heights.hpp"

#include "engine/assets/model_data.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/math/aabb.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace vlx::engine
{
    class TerrainMeshBuilder
    {
    public:
        TerrainMeshBuilder(const TerrainHeights& heights, float textureSize, core::ThreadPool& threadPool);

        assets::PackedMesh build();

    private:
        static constexpr uint32_t k_sideCount = 4;
        static constexpr float k_skirtMargin = 0.05f;

        struct Group
        {
            uint32_t firstIndex{0};
            uint32_t indexOffset{0};
            uint32_t indexCount{0};
        };

        struct Level
        {
            uint32_t step{1};
            uint32_t firstIndex{0};
            uint32_t indexCount{0};
            assets::GroupRange groups;
        };

        void addLevel(uint32_t step);
        void addGround(const Level& level);
        void addSkirts(const Level& level);
        void endGroup(const Level& level);
        std::vector<uint32_t> packIndices() const;

        uint32_t getGroundPoint(uint32_t column, uint32_t row) const;
        uint32_t getEdgePoint(uint32_t side, uint32_t place) const;
        uint32_t getSkirtPoint(uint32_t side, uint32_t place) const;
        uint32_t getVertexCount() const;

        void fillPiece(uint32_t piece, assets::PackedMesh& mesh) const;
        std::vector<assets::MeshVertex> makeVertices(uint32_t piece) const;
        float getSkirtDepth(std::span<const assets::MeshVertex> vertices, uint32_t side) const;
        float getError(std::span<const assets::MeshVertex> vertices, uint32_t step) const;
        assets::MeshVertex interpolate(std::span<const assets::MeshVertex> vertices, uint32_t point, uint32_t step) const;
        assets::TriangleGroup makeGroup(const Group& group, std::span<const assets::MeshVertex> vertices) const;

        const TerrainHeights& m_heights;
        core::ThreadPool& m_threadPool;
        float m_textureSize{1.0f};
        uint32_t m_steps{0};
        math::AABB m_bounds;
        std::vector<uint32_t> m_indices;
        std::vector<Group> m_groups;
        std::vector<Level> m_levels;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_TERRAIN_MESH_BUILDER_HPP

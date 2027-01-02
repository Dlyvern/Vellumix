#ifndef VLX_ENGINE_ASSETS_MESH_PACKER_HPP
#define VLX_ENGINE_ASSETS_MESH_PACKER_HPP

#include "engine/assets/model_data.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace vlx::engine::assets
{
    class MeshPacker
    {
    public:
        explicit MeshPacker(MeshData& mesh);

        void snapPositions();
        PackedMesh pack();

        static VertexGrid makeGrid(const math::AABB& bounds);
        static math::Vec3 snapPosition(const VertexGrid& grid, const math::Vec3& position);
        static PackedVertex packVertex(const VertexGrid& grid, const MeshVertex& vertex);

        static MeshVertex unpackVertex(const PackedMesh& mesh, uint32_t vertex);
        static uint32_t unpackIndex(const PackedMesh& mesh, uint32_t index);

    private:
        static uint32_t packNormal(const math::Vec3& normal);
        static math::Vec3 unpackNormal(float x, float z);
        static std::array<uint32_t, 3> getSteps(const VertexGrid& grid, const math::Vec3& position);

        math::AABB getBounds() const;
        std::vector<uint32_t> packIndices() const;

        MeshData& m_mesh;
        VertexGrid m_grid;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_MESH_PACKER_HPP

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

    private:
        static VertexGrid makeGrid(const math::AABB& bounds);
        static uint32_t packNormal(const math::Vec3& normal);
        static math::Vec3 unpackNormal(float x, float z);

        math::AABB getBounds() const;
        std::array<uint32_t, 3> getSteps(const math::Vec3& position) const;
        std::vector<uint32_t> packIndices() const;

        MeshData& m_mesh;
        VertexGrid m_grid;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_MESH_PACKER_HPP

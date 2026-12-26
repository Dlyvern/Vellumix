#ifndef VLX_ENGINE_ASSETS_MESH_OPTIMIZER_HPP
#define VLX_ENGINE_ASSETS_MESH_OPTIMIZER_HPP

#include "engine/assets/model_data.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace vlx::engine::assets
{
    class MeshOptimizer
    {
    public:
        explicit MeshOptimizer(MeshData& mesh);

        void addLevels(std::span<const uint32_t> fixedVertices = {});
        void reorder();

        float getKeptSurface() const;

    private:
        std::vector<unsigned char> makeVertexFlags(std::span<const uint32_t> fixedVertices) const;
        std::array<float, 5> getAttributeWeights(const MeshPart& part) const;
        void addLevels(MeshPart& part, const std::vector<unsigned char>& vertexFlags);
        GroupRange splitIntoGroups(uint32_t indexOffset, uint32_t indexCount);
        float getLargestExtent() const;
        double getSurface(uint32_t indexOffset, uint32_t indexCount) const;

        MeshData& m_mesh;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_MESH_OPTIMIZER_HPP

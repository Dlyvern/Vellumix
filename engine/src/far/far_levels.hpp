#ifndef VLX_ENGINE_FAR_LEVELS_HPP
#define VLX_ENGINE_FAR_LEVELS_HPP

#include "engine/assets/model_data.hpp"

#include <cstdint>
#include <vector>

namespace vlx::engine
{
    class FarLevels
    {
    public:
        static constexpr uint32_t k_count = 5;

        static uint32_t choose(float allowedError);
        static void removeFiner(assets::PackedMesh& mesh, uint32_t level);

    private:
        struct Kept
        {
            std::vector<assets::PackedVertex> vertices;
            std::vector<uint32_t> indices;
            std::vector<assets::TriangleGroup> groups;
            std::vector<uint32_t> newVertices;
        };

        static void keep(const assets::PackedMesh& mesh, Kept& kept, uint32_t& indexOffset, uint32_t indexCount, assets::GroupRange& groups);
        static void setIndices(assets::PackedMesh& mesh, std::vector<uint32_t> indices);
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_FAR_LEVELS_HPP

#ifndef VLX_ENGINE_FAR_SIMPLIFIER_HPP
#define VLX_ENGINE_FAR_SIMPLIFIER_HPP

#include "engine/assets/model_data.hpp"

#include "vellumix/math/math.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    class FarSimplifier
    {
    public:
        FarSimplifier(const assets::MeshData& joined, std::span<const uint32_t> fixedCorners);

        std::optional<assets::MeshData> simplify(const std::atomic<bool>& cancelled);
        std::vector<uint32_t> simplify(std::span<const uint32_t> indices, float allowedError) const;

    private:
        struct Face
        {
            uint32_t corner{0};
            math::Vec3 normal{0.0f};
        };

        std::array<float, 5> findWeights(std::span<const uint32_t> indices, float allowedError) const;

        uint32_t add(std::span<const uint32_t> indices);
        uint32_t addVertex(uint32_t joinedVertex, const std::optional<math::Vec3>& normal);
        std::vector<Face> findFaces(std::span<const uint32_t> indices) const;
        static math::Vec3 findNormal(std::span<const Face> faces, uint32_t corner, const math::Vec3& direction);

        const assets::MeshData& m_joined;
        std::vector<uint32_t> m_samePosition;
        std::vector<unsigned char> m_flags;

        assets::MeshData m_result;
        std::unordered_map<uint64_t, uint32_t> m_vertices;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_FAR_SIMPLIFIER_HPP

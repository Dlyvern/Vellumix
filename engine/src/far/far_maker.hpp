#ifndef VLX_ENGINE_FAR_MAKER_HPP
#define VLX_ENGINE_FAR_MAKER_HPP

#include "far/far_meshes.hpp"
#include "far/far_object.hpp"

#include "engine/assets/model_data.hpp"
#include "engine/cell_place.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <atomic>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace vlx::engine
{
    class FarMaker
    {
    public:
        explicit FarMaker(const FarMeshes& meshes);

        static math::Vec3 getOrigin(const CellPlace& place);
        std::optional<FarVersion> make(const CellPlace& place, std::span<const FarObject> objects, std::span<const FarObject> neighbours, const std::atomic<bool>& cancelled) const;

    private:
        static assets::MeshVertex place(const assets::MeshVertex& vertex, const math::Mat4& matrix, const math::Mat3& normalMatrix);
        static void add(const assets::MeshData& surface, const math::Mat4& matrix, std::vector<assets::MeshVertex>& vertices, std::vector<uint32_t>& indices);
        static uint64_t findSpot(const math::Vec3& position);

        assets::MeshData join(const math::Vec3& origin, std::span<const FarObject> objects, std::vector<FarMaterial>& materials) const;
        assets::MeshData findNeighbours(const math::Vec3& origin, const math::AABB& area, std::span<const FarObject> neighbours) const;
        std::vector<uint32_t> findSharedCorners(const assets::MeshData& joined, const assets::MeshData& neighbours) const;
        static void removeUnused(FarVersion& version);

        const FarMeshes& m_meshes;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_FAR_MAKER_HPP

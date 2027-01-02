#ifndef VLX_ENGINE_PLACED_MESHES_HPP
#define VLX_ENGINE_PLACED_MESHES_HPP

#include "engine/asset_store.hpp"

#include "vellumix/core/handle.hpp"
#include "vellumix/core/pool.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <utility>

namespace vlx::engine
{
    using PlacedId = core::Handle<struct PlacedTag>;

    struct PlacedMesh
    {
        MeshId mesh;
        math::Mat4 matrix{1.0f};
        bool isVisible{true};
    };

    class PlacedMeshes
    {
    public:
        PlacedMeshes() = default;
        PlacedMeshes(const PlacedMeshes&) = delete;
        PlacedMeshes& operator=(const PlacedMeshes&) = delete;

        PlacedId add(const PlacedMesh& mesh)
        {
            ++m_revision;
            return m_meshes.add(mesh);
        }

        void setVisible(PlacedId id, bool isVisible)
        {
            PlacedMesh* mesh = m_meshes.get(id);

            if(mesh && std::exchange(mesh->isVisible, isVisible) != isVisible)
                ++m_revision;
        }

        void remove(PlacedId id)
        {
            if(!m_meshes.get(id))
                return;

            ++m_revision;
            m_meshes.remove(id);
        }

        const PlacedMesh* get(PlacedId id) const { return m_meshes.get(id); }

        template<typename Fn>
        void each(Fn&& fn)
        {
            m_meshes.forEachWithHandle([&fn](PlacedId id, const PlacedMesh& mesh) { fn(id, mesh); });
        }

        uint32_t getCount() const { return m_meshes.getCount(); }
        uint64_t getRevision() const { return m_revision; }

    private:
        core::Pool<PlacedMesh, PlacedId> m_meshes;
        uint64_t m_revision{1};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PLACED_MESHES_HPP

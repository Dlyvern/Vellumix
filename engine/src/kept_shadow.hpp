#ifndef VLX_ENGINE_KEPT_SHADOW_HPP
#define VLX_ENGINE_KEPT_SHADOW_HPP

#include "render_scene.hpp"

#include "vellumix/math/frustum.hpp"

#include <cstdint>
#include <optional>

namespace vlx::engine
{
    class KeptShadow
    {
    public:
        bool isDrawn() const;
        void forget();
        void finishDrawing(bool succeeded, const RenderScene& scene);

        bool mayMove() const;
        bool hasOutdatedPlants(const RenderScene& scene, const math::Frustum& area);
        bool hasOutdatedHoles(const RenderScene& scene, const math::Frustum& area);

    private:
        bool m_drawn{false};
        std::optional<bool> m_holdsPlants;
        std::optional<bool> m_holdsHoles;
        uint64_t m_windRevision{0};
        float m_materialTime{0.0f};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_KEPT_SHADOW_HPP

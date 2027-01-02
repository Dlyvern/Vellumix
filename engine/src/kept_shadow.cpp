#include "kept_shadow.hpp"

namespace vlx::engine
{
    bool KeptShadow::isDrawn() const
    {
        return m_drawn;
    }

    void KeptShadow::forget()
    {
        m_drawn = false;
        m_holdsPlants.reset();
        m_holdsHoles.reset();
    }

    void KeptShadow::finishDrawing(bool succeeded, const RenderScene& scene)
    {
        if(!succeeded)
        {
            forget();
            return;
        }

        m_drawn = true;
        m_windRevision = scene.getWindRevision();
        m_materialTime = scene.getMaterialTime();
    }

    bool KeptShadow::mayMove() const
    {
        return m_holdsPlants.value_or(true) || m_holdsHoles.value_or(false);
    }

    bool KeptShadow::hasOutdatedPlants(const RenderScene& scene, const math::Frustum& area)
    {
        if(m_windRevision == scene.getWindRevision())
            return false;

        if(!m_holdsPlants)
            m_holdsPlants = scene.hasPlants(area);

        return *m_holdsPlants;
    }

    bool KeptShadow::hasOutdatedHoles(const RenderScene& scene, const math::Frustum& area)
    {
        if(m_materialTime == scene.getMaterialTime())
            return false;

        if(!m_holdsHoles)
            m_holdsHoles = scene.hasMovingHoles(area);

        return *m_holdsHoles;
    }
} //namespace vlx::engine

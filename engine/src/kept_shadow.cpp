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
    }

    void KeptShadow::finishDrawing(bool succeeded, uint64_t windRevision)
    {
        if(!succeeded)
        {
            forget();
            return;
        }

        m_drawn = true;
        m_windRevision = windRevision;
    }

    bool KeptShadow::mayHoldPlants() const
    {
        return m_holdsPlants.value_or(true);
    }

    bool KeptShadow::hasOutdatedPlants(const RenderScene& scene, const math::Frustum& area)
    {
        if(m_windRevision == scene.getWindRevision())
            return false;

        if(!m_holdsPlants)
            m_holdsPlants = scene.hasPlants(area);

        return *m_holdsPlants;
    }
} //namespace vlx::engine

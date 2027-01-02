#include "engine/material_clock.hpp"

#include <cmath>

namespace vlx::engine
{
    void MaterialClock::advance(float seconds)
    {
        m_time = std::fmod(m_time + static_cast<double>(seconds), static_cast<double>(k_loop));
    }

    float MaterialClock::getTime() const
    {
        return static_cast<float>(m_time);
    }
} //namespace vlx::engine

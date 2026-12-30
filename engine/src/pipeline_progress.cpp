#include "engine/pipeline_progress.hpp"

namespace vlx::engine
{
    void PipelineProgress::update(uint32_t left)
    {
        if(m_left == 0)
            m_total = left;
        else if(left > m_left)
            m_total += left - m_left;

        m_left = left;
    }

    bool PipelineProgress::isFinished() const
    {
        return m_left == 0;
    }

    uint32_t PipelineProgress::getLeft() const
    {
        return m_left;
    }

    uint32_t PipelineProgress::getTotal() const
    {
        return m_total;
    }

    float PipelineProgress::getFraction() const
    {
        return m_total > 0 ? 1.0f - static_cast<float>(m_left) / static_cast<float>(m_total) : 1.0f;
    }
} //namespace vlx::engine

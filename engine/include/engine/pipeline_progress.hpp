#ifndef VLX_ENGINE_PIPELINE_PROGRESS_HPP
#define VLX_ENGINE_PIPELINE_PROGRESS_HPP

#include <cstdint>

namespace vlx::engine
{
    class PipelineProgress
    {
    public:
        void update(uint32_t left);

        bool isFinished() const;
        uint32_t getLeft() const;
        uint32_t getTotal() const;
        float getFraction() const;

    private:
        uint32_t m_left{0};
        uint32_t m_total{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PIPELINE_PROGRESS_HPP

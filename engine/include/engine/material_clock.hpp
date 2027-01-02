#ifndef VLX_ENGINE_MATERIAL_CLOCK_HPP
#define VLX_ENGINE_MATERIAL_CLOCK_HPP

namespace vlx::engine
{
    class MaterialClock
    {
    public:
        static constexpr float k_loop = 4096.0f;

        void advance(float seconds);

        float getTime() const;

    private:
        double m_time{0.0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MATERIAL_CLOCK_HPP

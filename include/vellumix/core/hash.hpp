#ifndef VLX_CORE_HASH_HPP
#define VLX_CORE_HASH_HPP

#include <cstdint>

namespace vlx::core
{
    class Hash
    {
    public:
        constexpr void add(uint64_t value)
        {
            m_value = mix((m_value ^ value) + k_step);
        }

        constexpr uint64_t get() const
        {
            return m_value;
        }

    private:
        static constexpr uint64_t k_step = 0x9e3779b97f4a7c15;
        static constexpr uint64_t k_firstMultiplier = 0xbf58476d1ce4e5b9;
        static constexpr uint64_t k_secondMultiplier = 0x94d049bb133111eb;

        static constexpr uint64_t mix(uint64_t value)
        {
            value = (value ^ (value >> 30)) * k_firstMultiplier;
            value = (value ^ (value >> 27)) * k_secondMultiplier;
            return value ^ (value >> 31);
        }

        uint64_t m_value{0};
    };
} //namespace vlx::core

#endif //VLX_CORE_HASH_HPP

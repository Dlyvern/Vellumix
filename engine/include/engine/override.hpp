#ifndef VLX_ENGINE_OVERRIDE_HPP
#define VLX_ENGINE_OVERRIDE_HPP

namespace vlx::engine
{
    template<typename T>
    struct Override
    {
        T value{};
        bool enabled{false};

        Override& operator=(const T& newValue)
        {
            value = newValue;
            enabled = true;
            return *this;
        }

        bool operator==(const Override&) const = default;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_OVERRIDE_HPP

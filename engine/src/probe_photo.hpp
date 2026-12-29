#ifndef VLX_ENGINE_PROBE_PHOTO_HPP
#define VLX_ENGINE_PROBE_PHOTO_HPP

#include "vellumix/math/math.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace vlx::engine
{
    class ProbePhoto
    {
    public:
        ProbePhoto(std::span<const uint32_t> words, size_t texels);

        float getDistance(size_t texel) const;

        static std::vector<math::Vec3> makeDirections(uint32_t detail);

    private:
        std::span<const uint32_t> m_distances;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_PHOTO_HPP

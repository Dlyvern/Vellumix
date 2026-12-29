#include "probe_photo.hpp"

#include "probe_faces.hpp"

#include "glm/gtc/packing.hpp"

namespace vlx::engine
{
    ProbePhoto::ProbePhoto(std::span<const uint32_t> words, size_t texels) : m_distances(words.subspan(texels + texels / 2, texels / 2))
    {

    }

    float ProbePhoto::getDistance(size_t texel) const
    {
        return glm::unpackHalf1x16(static_cast<uint16_t>(m_distances[texel / 2] >> (texel % 2 * 16)));
    }

    std::vector<math::Vec3> ProbePhoto::makeDirections(uint32_t detail)
    {
        const uint32_t width = k_probeFacesX * detail;
        const uint32_t height = k_probeFacesY * detail;

        std::vector<math::Vec3> directions;
        directions.reserve(static_cast<size_t>(width) * height);

        for(uint32_t y = 0; y < height; ++y)
        {
            for(uint32_t x = 0; x < width; ++x)
            {
                const ProbeFace& face = k_probeFaces[(y / detail) * k_probeFacesX + x / detail];
                const math::Vec3 right = math::cross(face.forward, face.up);
                const math::Vec3 up = math::cross(right, face.forward);
                const math::Vec2 position = (math::Vec2(x % detail, y % detail) + 0.5f) / static_cast<float>(detail) * 2.0f - 1.0f;

                directions.push_back(math::normalize(face.forward + right * position.x - up * position.y));
            }
        }

        return directions;
    }
} //namespace vlx::engine

#ifndef VLX_ENGINE_SCENE_LOOK_HPP
#define VLX_ENGINE_SCENE_LOOK_HPP

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace vlx::engine
{
    class SceneLook
    {
    public:
        struct Object
        {
            uint64_t checksum{0};
            math::AABB bounds;
        };

        SceneLook() = default;
        explicit SceneLook(std::vector<Object> objects);

        static uint64_t addPlace(uint64_t checksum, const math::Mat4& model, const math::AABB& meshBounds);

        std::vector<math::AABB> findDifferences(const SceneLook& other) const;
        std::span<const Object> getObjects() const;

        bool operator==(const SceneLook& other) const;

    private:
        std::vector<Object> m_objects;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_LOOK_HPP

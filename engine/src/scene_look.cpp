#include "scene_look.hpp"

#include "assets/binary_file.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <utility>

namespace vlx::engine
{
    SceneLook::SceneLook(std::vector<Object> objects) : m_objects(std::move(objects))
    {
        std::ranges::sort(m_objects, {}, &Object::checksum);
    }

    uint64_t SceneLook::addPlace(uint64_t checksum, const math::Mat4& model, const math::AABB& meshBounds)
    {
        constexpr double k_stepsPerMetre = 1000.0;

        const math::Vec3& low = meshBounds.min;
        const math::Vec3& high = meshBounds.max;
        const std::array corners{low, math::Vec3(high.x, low.y, low.z), math::Vec3(low.x, high.y, low.z), math::Vec3(low.x, low.y, high.z)};

        std::array<int64_t, corners.size() * 3> steps{};
        size_t next = 0;

        for(const math::Vec3& corner : corners)
        {
            const math::Vec3 position(model * math::Vec4(corner, 1.0f));

            for(int axis = 0; axis < 3; ++axis)
                steps[next++] = std::llround(position[axis] * k_stepsPerMetre);
        }

        return assets::addToChecksum(checksum, steps.data(), sizeof(steps));
    }

    std::vector<math::AABB> SceneLook::findDifferences(const SceneLook& other) const
    {
        std::vector<Object> different;
        std::ranges::set_symmetric_difference(m_objects, other.m_objects, std::back_inserter(different), {}, &Object::checksum, &Object::checksum);

        std::vector<math::AABB> areas;
        areas.reserve(different.size());

        for(const Object& object : different)
            areas.push_back(object.bounds);

        return areas;
    }

    std::span<const SceneLook::Object> SceneLook::getObjects() const
    {
        return m_objects;
    }

    bool SceneLook::operator==(const SceneLook& other) const
    {
        return std::ranges::equal(m_objects, other.m_objects, {}, &Object::checksum, &Object::checksum);
    }
} //namespace vlx::engine

#include "engine/post_process_box.hpp"

namespace vlx::engine
{
    PostProcessBox PostProcessBox::make(Entity entity, const components::PostProcessVolume& volume)
    {
        const math::Mat4 world = entity.getWorldMatrix();
        const math::Vec3 scale(math::length(math::Vec3(world[0])), math::length(math::Vec3(world[1])), math::length(math::Vec3(world[2])));

        PostProcessBox box;
        box.center = math::Vec3(world[3]);
        box.axes = math::Mat3(math::toMat4(math::normalize(entity.getWorldRotation())));
        box.halfSize = glm::abs(volume.size) * scale * 0.5f;
        return box;
    }

    float PostProcessBox::getDistance(const math::Vec3& position) const
    {
        const math::Vec3 offset = position - center;
        const math::Vec3 place(math::dot(offset, axes[0]), math::dot(offset, axes[1]), math::dot(offset, axes[2]));

        return math::length(glm::max(glm::abs(place) - halfSize, math::Vec3(0.0f)));
    }

    float PostProcessBox::getCubicMeters() const
    {
        return halfSize.x * halfSize.y * halfSize.z * 8.0f;
    }
} //namespace vlx::engine

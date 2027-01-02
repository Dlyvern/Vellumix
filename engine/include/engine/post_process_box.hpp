#ifndef VLX_ENGINE_POST_PROCESS_BOX_HPP
#define VLX_ENGINE_POST_PROCESS_BOX_HPP

#include "engine/components/post_process_volume.hpp"
#include "engine/scene.hpp"

#include "vellumix/math/math.hpp"

namespace vlx::engine
{
    struct PostProcessBox
    {
        math::Vec3 center{0.0f};
        math::Mat3 axes{1.0f};
        math::Vec3 halfSize{0.0f};

        static PostProcessBox make(Entity entity, const components::PostProcessVolume& volume);

        float getDistance(const math::Vec3& position) const;
        float getCubicMeters() const;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_POST_PROCESS_BOX_HPP

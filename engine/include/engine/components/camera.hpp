#ifndef VLX_ENGINE_COMPONENTS_CAMERA_HPP
#define VLX_ENGINE_COMPONENTS_CAMERA_HPP

namespace vlx::engine::components
{
    struct Camera
    {
        float fieldOfView{60.0f};
        float nearPlane{0.1f};
        float farPlane{1000.0f};

        bool operator==(const Camera&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_CAMERA_HPP

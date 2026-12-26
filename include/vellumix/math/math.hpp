#ifndef VLX_MATH_MATH_HPP
#define VLX_MATH_MATH_HPP

#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
#include "glm/gtc/quaternion.hpp"

namespace vlx::math
{
    using Vec2 = glm::vec2;
    using Vec3 = glm::vec3;
    using Vec4 = glm::vec4;
    using IVec3 = glm::ivec3;
    using Mat3 = glm::mat3;
    using Mat4 = glm::mat4;
    using Quat = glm::quat;

    inline constexpr float k_pi = 3.14159265358979323846f;

    // Angles are in radians everywhere, convert with these
    inline float radians(float degrees) { return glm::radians(degrees); }
    inline float degrees(float radians) { return glm::degrees(radians); }

    inline float dot(const Vec3& a, const Vec3& b) { return glm::dot(a, b); }
    inline Vec3 cross(const Vec3& a, const Vec3& b) { return glm::cross(a, b); }
    inline float length(const Vec3& v) { return glm::length(v); }
    inline Vec3 normalize(const Vec3& v) { return glm::normalize(v); }
    inline Vec3 min(const Vec3& a, const Vec3& b) { return glm::min(a, b); }
    inline Vec3 max(const Vec3& a, const Vec3& b) { return glm::max(a, b); }

    inline Mat4 identity() { return Mat4(1.0f); }
    inline Mat4 inverse(const Mat4& m) { return glm::inverse(m); }
    inline Mat4 transpose(const Mat4& m) { return glm::transpose(m); }
    inline Mat3 inverse(const Mat3& m) { return glm::inverse(m); }
    inline float determinant(const Mat3& m) { return glm::determinant(m); }
    inline bool isMirrored(const Mat4& m) { return determinant(Mat3(m)) < 0.0f; }

    inline Mat4 translate(const Mat4& m, const Vec3& offset) { return glm::translate(m, offset); }
    inline Mat4 rotate(const Mat4& m, float angle, const Vec3& axis) { return glm::rotate(m, angle, axis); }
    inline Mat4 scale(const Mat4& m, const Vec3& factor) { return glm::scale(m, factor); }

    inline Quat angleAxis(float angle, const Vec3& axis) { return glm::angleAxis(angle, axis); }
    inline Mat4 toMat4(const Quat& q) { return glm::mat4_cast(q); }
    inline Vec3 eulerAngles(const Quat& q) { return glm::eulerAngles(q); }
    inline Quat fromEuler(const Vec3& angles) { return Quat(angles); }
    inline Quat toQuat(const Mat3& m) { return glm::quat_cast(m); }
    inline Quat normalize(const Quat& q) { return glm::normalize(q); }

    inline Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& up) { return glm::lookAt(eye, target, up); }

    // Ready for Vulkan: depth 0..1 and Y flipped, so +Y is up on screen
    inline Mat4 perspective(float fovY, float aspect, float zNear, float zFar)
    {
        Mat4 projection = glm::perspective(fovY, aspect, zNear, zFar);
        projection[1][1] *= -1.0f;
        return projection;
    }

    // Ready for Vulkan: depth 0..1 and Y flipped, so +Y is up on screen
    inline math::Mat4 ortho(float left, float right, float bottom,  float top, float nearPlane, float farPlane) noexcept
    {
        Mat4 result{1.0f};

        result[0][0] = 2.0f / (right - left);
        result[1][1] = -2.0f / (top - bottom);
        result[2][2] = 1.0f / (nearPlane - farPlane);

        result[3][0] = -(right + left) / (right - left);
        result[3][1] = (top + bottom) / (top - bottom);
        result[3][2] = nearPlane / (nearPlane - farPlane);

        return result;
    }

    template<typename T>
    constexpr T clamp(T value, T minValue, T maxValue) noexcept
    {
        if (value < minValue)
            return minValue;

        if (value > maxValue)
            return maxValue;

        return value;
    }
} //namespace vlx::math

#endif //VLX_MATH_MATH_HPP

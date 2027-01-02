#ifndef VLX_PHYSICS_CHARACTER_HPP
#define VLX_PHYSICS_CHARACTER_HPP

#include "vellumix/physics/body.hpp"
#include "vellumix/physics/ray.hpp"
#include "vellumix/physics/shape.hpp"

#include "vellumix/core/handle.hpp"
#include "vellumix/math/math.hpp"

#include <vector>

namespace vlx::physics
{
    class World;

    using CharacterId = core::Handle<struct CharacterTag>;

    struct CharacterDesc
    {
        Capsule capsule{.radius = 0.3f, .height = 1.8f};
        math::Vec3 center{0.0f, 0.9f, 0.0f};
        std::vector<Shape> parts;
        math::Vec3 position{0.0f};
        math::Quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
        math::Vec3 velocity{0.0f};
        bool isOnGround{false};
        float steepestSlope{math::radians(50.0f)};
        float stepHeight{0.4f};
        float mass{75.0f};
        float strength{300.0f};
        float gravityScale{1.0f};
        BodyFilter filter;
    };

    class Character
    {
    public:
        Character() = default;

        bool isValid() const;
        CharacterId getId() const;
        Body getBody() const;

        void walk(const math::Vec3& velocity);
        void jump(float speed);
        bool isOnGround() const;
        math::Vec3 getWalkVelocity() const;
        math::Vec3 getVelocity() const;

        math::Vec3 getPosition() const;
        void setPosition(const math::Vec3& position);
        void setRotation(const math::Quat& rotation);

        void destroy();

        bool operator==(const Character&) const = default;

    private:
        friend class World;

        Character(World* world, CharacterId id);

        World* m_world{nullptr};
        CharacterId m_id;
    };
} //namespace vlx::physics

#endif //VLX_PHYSICS_CHARACTER_HPP

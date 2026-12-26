#ifndef VLX_ENGINE_PHYSICS_RUNNER_HPP
#define VLX_ENGINE_PHYSICS_RUNNER_HPP

#include "engine/components/physics.hpp"
#include "engine/components/transform.hpp"
#include "engine/scene.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/physics/world.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace vlx::engine
{
    class PhysicsRunner
    {
    public:
        PhysicsRunner() = default;
        PhysicsRunner(const PhysicsRunner&) = delete;
        PhysicsRunner& operator=(const PhysicsRunner&) = delete;

        void start(Scene& scene);
        void stop();

        void step(float deltaTime);

        void showExact();
        void showBetweenSteps(float stepFraction);

    private:
        static constexpr float k_minSize = 0.001f;

        struct Pose
        {
            math::Vec3 position{0.0f};
            math::Quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
        };

        struct SceneBody
        {
            bool isDynamic() const;

            Entity entity;
            Entity parent;
            std::optional<components::RigidBody> settings;
            std::vector<physics::Shape> shapes;
            math::Mat3 stretch{1.0f};
            physics::Body body;

            components::Transform knownTransform;
            math::Mat4 knownParent{1.0f};
            Pose previous;
            Pose current;
            uint32_t depth{0};
            bool needsStop{false};
            bool canWrite{false};
        };

        struct BodyList
        {
            SceneBody* find(Entity entity);
            SceneBody& add(Entity entity, BodyList& old);

            std::vector<SceneBody> bodies;
            std::vector<uint32_t> indices;
        };

        struct Link
        {
            Entity entity;
            components::Transform transform;
        };

        bool hasSceneChanged() const;
        void collectBodies();
        void collectNested();
        bool takeTransforms(float deltaTime);
        void createBody(SceneBody& body, const SceneBody* known);
        void show(float stepFraction);

        template<typename Component>
        bool hasChanged(const std::vector<Component>& known) const;

        template<typename Component>
        void remember(std::vector<Component>& known) const;

        template<typename Collider>
        void collectShapes(BodyList& old);

        static Entity findBodyEntity(Entity collider);
        static bool isUntouched(const SceneBody& body);
        static void rememberTransform(SceneBody& body);
        static void write(SceneBody& body, const Pose& pose);
        static Pose getPose(Entity entity);
        static Pose blend(const SceneBody& body, float stepFraction);
        static math::Mat3 getStretch(Entity entity);
        static bool isNear(const math::Mat3& first, const math::Mat3& second);

        static physics::Shape makeShape(const components::BoxCollider& collider, const math::Mat4& toBody);
        static physics::Shape makeShape(const components::SphereCollider& collider, const math::Mat4& toBody);
        static physics::Shape makeShape(const components::CapsuleCollider& collider, const math::Mat4& toBody);

        Scene* m_scene{nullptr};
        uint64_t m_revision{0};
        std::vector<components::RigidBody> m_rigidBodies;
        std::vector<components::BoxCollider> m_boxes;
        std::vector<components::SphereCollider> m_spheres;
        std::vector<components::CapsuleCollider> m_capsules;
        std::vector<Link> m_links;

        std::unique_ptr<physics::World> m_world;
        BodyList m_bodies;
        std::vector<uint32_t> m_indexOfBody;
        std::vector<uint32_t> m_moving;
        std::vector<uint32_t> m_nested;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PHYSICS_RUNNER_HPP

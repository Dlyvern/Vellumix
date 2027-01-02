#ifndef VLX_ENGINE_PHYSICS_RUNNER_HPP
#define VLX_ENGINE_PHYSICS_RUNNER_HPP

#include "engine/components/physics.hpp"
#include "engine/components/transform.hpp"
#include "engine/ray.hpp"
#include "engine/scene.hpp"
#include "engine/touch_list.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/physics/world.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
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
        std::span<const TouchChange> getTouchChanges() const;

        void showExact();
        void showBetweenSteps(float stepFraction);

        physics::Body findBody(Entity entity);
        physics::Character findCharacter(Entity entity);
        static Entity findBodyEntity(Entity collider);

        std::optional<RayHit> raycast(const Ray& ray);
        std::vector<Entity> findInSphere(const math::Vec3& center, float radius, Entity ignore);

    private:
        static constexpr float k_minSize = 0.001f;

        struct Untouched
        {
            bool position{false};
            bool rotation{false};
        };

        struct Pose
        {
            math::Vec3 position{0.0f};
            math::Quat rotation{1.0f, 0.0f, 0.0f, 0.0f};

            bool operator==(const Pose&) const = default;
        };

        struct Link
        {
            Entity entity;
            components::Transform transform;
        };

        struct ShapeList
        {
            std::vector<physics::Shape> shapes;
            std::vector<Entity> colliders;
        };

        struct SceneBody
        {
            bool isMovedByPhysics() const;
            const ShapeList& getShapesOf(const physics::Body& which) const;

            Entity entity;
            Entity parent;
            std::optional<components::RigidBody> settings;
            std::optional<components::Character> character;
            ShapeList solid;
            ShapeList area;
            std::vector<Link> links;
            math::Mat3 stretch{1.0f};
            physics::Body body;
            physics::Character mover;
            physics::Body areaBody;
            Pose areaPose;
            bool areaNeedsStop{false};

            components::Transform knownTransform;
            math::Mat4 knownParent{1.0f};
            Pose previous;
            Pose current;
            uint32_t depth{0};
            bool needsStop{false};
            Untouched untouched;
        };

        class BodyList
        {
        public:
            SceneBody* find(EntityId entity);
            SceneBody& get(uint32_t slot);
            uint32_t add(SceneBody body);
            void remove(EntityId entity);

            std::vector<SceneBody>& getSlots();

        private:
            std::vector<SceneBody> m_slots;
            std::vector<uint32_t> m_freeSlots;
            std::vector<uint32_t> m_slotOfEntity;
        };

        template<typename Component>
        struct Known
        {
            EntityId entity;
            Component value;
        };

        void findChanges();
        void markTree(Entity entity);
        void markEverything();

        template<typename Component>
        void findChanged(std::vector<Known<Component>>& known);

        void updateBodies();
        bool updateBody(Entity entity);
        SceneBody describe(Entity entity, const SceneBody* known);
        bool collectShapes(SceneBody& body, Entity entity, const math::Mat4& toBody);

        template<typename Collider>
        bool addShape(SceneBody& body, Entity entity, const math::Mat4& toBody);

        void createBody(SceneBody& body, const SceneBody* known);
        void addToWorld(SceneBody& body, physics::Body knownBody, physics::Character knownMover);
        physics::Body addBody(const SceneBody& body, const physics::Body& known);
        physics::Character addCharacter(const SceneBody& body, const physics::Character& known);
        const SceneBody* findUpdated(Entity entity);
        void rememberSlot(uint32_t slot);
        void makeRoom();

        const SceneBody& findOwner(const physics::Body& body);
        TouchList::Side findSide(const physics::Body& body, uint32_t shape);
        physics::BodyFilter leaveOut(Entity ignored);

        void collectNested();
        void takeTransforms(float deltaTime);
        void collectTouches();
        void show(float stepFraction);

        static bool isCollider(Entity entity);
        static bool ownsColliders(Entity entity);
        static bool isUntouched(const SceneBody& body);
        static Untouched findUntouched(const SceneBody& body);
        static void rememberTransform(SceneBody& body);
        static void moveArea(SceneBody& body, float deltaTime);
        static void write(SceneBody& body, const Pose& pose, Untouched untouched);
        static Pose getPose(Entity entity);
        static Pose blend(const SceneBody& body, float stepFraction);
        static math::Mat3 getStretch(Entity entity);
        static bool isNear(const math::Mat3& first, const math::Mat3& second);

        static physics::Shape makeShape(const components::BoxCollider& collider, const math::Mat4& toBody);
        static physics::Shape makeShape(const components::SphereCollider& collider, const math::Mat4& toBody);
        static physics::Shape makeShape(const components::CapsuleCollider& collider, const math::Mat4& toBody);

        Scene* m_scene{nullptr};
        uint64_t m_revision{0};
        std::vector<Known<components::RigidBody>> m_rigidBodies;
        std::vector<Known<components::Character>> m_characters;
        std::vector<Known<components::BoxCollider>> m_boxes;
        std::vector<Known<components::SphereCollider>> m_spheres;
        std::vector<Known<components::CapsuleCollider>> m_capsules;
        std::vector<EntityId> m_ownerOfCollider;
        std::vector<Entity> m_changed;

        std::unique_ptr<physics::World> m_world;
        uint32_t m_maxBodies{0};
        BodyList m_bodies;
        std::vector<uint32_t> m_slotOfBody;
        std::vector<uint32_t> m_moving;
        std::vector<uint32_t> m_nested;
        TouchList m_touches;
        bool m_mustCollectNested{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PHYSICS_RUNNER_HPP

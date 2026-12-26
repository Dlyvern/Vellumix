#include "engine/physics_runner.hpp"

#include "engine/components/name.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vlx::engine
{
    bool PhysicsRunner::SceneBody::isDynamic() const
    {
        return settings && !settings->kinematic;
    }

    PhysicsRunner::SceneBody* PhysicsRunner::BodyList::find(Entity entity)
    {
        const uint32_t slot = entity.getId().index;

        if(slot >= indices.size() || indices[slot] >= bodies.size() || bodies[indices[slot]].entity != entity)
            return nullptr;

        return &bodies[indices[slot]];
    }

    PhysicsRunner::SceneBody& PhysicsRunner::BodyList::add(Entity entity, BodyList& old)
    {
        const uint32_t slot = entity.getId().index;

        if(slot >= indices.size())
            indices.resize(slot + 1, UINT32_MAX);

        indices[slot] = static_cast<uint32_t>(bodies.size());

        SceneBody& body = bodies.emplace_back();
        body.entity = entity;
        body.parent = entity.getParent();
        body.stretch = getStretch(entity);

        if(const SceneBody* known = old.find(entity); known && isNear(known->stretch, body.stretch))
            body.stretch = known->stretch;

        return body;
    }

    void PhysicsRunner::start(Scene& scene)
    {
        stop();
        m_scene = &scene;
        collectBodies();
    }

    void PhysicsRunner::stop()
    {
        m_scene = nullptr;
        m_bodies = {};
        m_indexOfBody.clear();
        m_moving.clear();
        m_nested.clear();
        m_links.clear();
        m_world.reset();
    }

    void PhysicsRunner::step(float deltaTime)
    {
        if(!m_scene)
            return;

        if(hasSceneChanged())
            collectBodies();

        if(!m_world)
            return;

        if(takeTransforms(deltaTime))
            collectBodies();

        m_world->step(deltaTime);
        m_moving.clear();

        for(const uint32_t index : m_nested)
            m_bodies.bodies[index].previous = m_bodies.bodies[index].current;

        for(const physics::Body& moved : m_world->getMovedBodies())
        {
            const uint32_t index = m_indexOfBody[moved.getId().index];
            SceneBody& body = m_bodies.bodies[index];

            if(!body.isDynamic())
                continue;

            body.previous = body.current;
            body.current = {moved.getPosition(), moved.getRotation()};

            if(body.depth == 0)
                m_moving.push_back(index);
        }

        showExact();
    }

    void PhysicsRunner::showExact()
    {
        show(1.0f);
    }

    void PhysicsRunner::showBetweenSteps(float stepFraction)
    {
        show(stepFraction);
    }

    void PhysicsRunner::show(float stepFraction)
    {
        for(const uint32_t index : m_nested)
            m_bodies.bodies[index].canWrite = isUntouched(m_bodies.bodies[index]);

        for(const uint32_t index : m_moving)
        {
            if(SceneBody& body = m_bodies.bodies[index]; isUntouched(body))
                write(body, blend(body, stepFraction));
        }

        for(const uint32_t index : m_nested)
        {
            if(SceneBody& body = m_bodies.bodies[index]; body.canWrite)
                write(body, blend(body, stepFraction));
        }
    }

    bool PhysicsRunner::hasSceneChanged() const
    {
        if(m_scene->getRevision() != m_revision)
            return true;

        if(hasChanged(m_rigidBodies) || hasChanged(m_boxes) || hasChanged(m_spheres) || hasChanged(m_capsules))
            return true;

        return std::ranges::any_of(m_links, [](const Link& link) { return link.entity.getTransform() != link.transform; });
    }

    template<typename Component>
    bool PhysicsRunner::hasChanged(const std::vector<Component>& known) const
    {
        bool changed = false;
        size_t index = 0;
        m_scene->each<Component>([&](Entity, const Component& component) { changed |= component != known[index++]; });
        return changed;
    }

    template<typename Component>
    void PhysicsRunner::remember(std::vector<Component>& known) const
    {
        known.clear();
        m_scene->each<Component>([&known](Entity, const Component& component) { known.push_back(component); });
    }

    void PhysicsRunner::collectBodies()
    {
        BodyList old = std::exchange(m_bodies, {});

        m_revision = m_scene->getRevision();
        m_links.clear();
        m_moving.clear();
        m_indexOfBody.clear();

        remember(m_rigidBodies);
        remember(m_boxes);
        remember(m_spheres);
        remember(m_capsules);

        m_scene->each<components::RigidBody>([this, &old](Entity entity, const components::RigidBody& settings)
        {
            m_bodies.add(entity, old).settings = settings;
        });

        collectShapes<components::BoxCollider>(old);
        collectShapes<components::SphereCollider>(old);
        collectShapes<components::CapsuleCollider>(old);

        if(!m_world && !m_bodies.bodies.empty())
        {
            physics::WorldDesc desc;
            desc.maxBodies = std::max(desc.maxBodies, static_cast<uint32_t>(m_bodies.bodies.size()) * 2);
            m_world = physics::World::create(desc);
        }

        if(!m_world)
            return;

        for(uint32_t index = 0; index < m_bodies.bodies.size(); ++index)
        {
            SceneBody& body = m_bodies.bodies[index];
            SceneBody* known = old.find(body.entity);

            if(known && known->settings == body.settings && known->shapes == body.shapes)
            {
                body.body = std::exchange(known->body, {});
                body.knownTransform = known->knownTransform;
                body.knownParent = known->knownParent;
                body.previous = known->previous;
                body.current = known->current;
                body.needsStop = known->needsStop;
            }
            else
            {
                createBody(body, known);
            }

            if(!body.body.isValid())
                continue;

            const uint32_t slot = body.body.getId().index;

            if(slot >= m_indexOfBody.size())
                m_indexOfBody.resize(slot + 1);

            m_indexOfBody[slot] = index;
        }

        for(SceneBody& body : old.bodies)
            body.body.destroy();

        collectNested();
    }

    template<typename Collider>
    void PhysicsRunner::collectShapes(BodyList& old)
    {
        m_scene->each<Collider>([this, &old](Entity entity, const Collider& collider)
        {
            const Entity owner = findBodyEntity(entity);
            SceneBody* found = m_bodies.find(owner);
            SceneBody& body = found ? *found : m_bodies.add(owner, old);
            math::Mat4 toOwner = math::identity();

            for(Entity link = entity; link != owner; link = link.getParent())
            {
                toOwner = link.getTransform().matrix() * toOwner;
                m_links.push_back({link, link.getTransform()});
            }

            body.shapes.push_back(makeShape(collider, math::Mat4(body.stretch) * toOwner));
        });
    }

    void PhysicsRunner::collectNested()
    {
        m_nested.clear();

        for(uint32_t index = 0; index < m_bodies.bodies.size(); ++index)
        {
            SceneBody& body = m_bodies.bodies[index];

            if(!body.isDynamic() || !body.body.isValid())
                continue;

            for(Entity parent = body.parent; parent.isValid(); parent = parent.getParent())
            {
                const SceneBody* above = m_bodies.find(parent);
                body.depth += above && above->isDynamic() ? 1 : 0;
            }

            if(body.depth > 0)
                m_nested.push_back(index);
        }

        std::ranges::sort(m_nested, {}, [this](uint32_t index) { return m_bodies.bodies[index].depth; });
    }

    void PhysicsRunner::createBody(SceneBody& body, const SceneBody* known)
    {
        const Pose pose = getPose(body.entity);
        body.previous = pose;
        body.current = pose;
        rememberTransform(body);

        if(body.shapes.empty())
        {
            const auto* name = body.entity.get<components::Name>();
            VLX_WARN("{} has a Rigid Body but no collider, so physics leaves it alone", name ? name->value : "An entity without a name");
            return;
        }

        physics::BodyDesc desc;
        desc.shapes = body.shapes;
        desc.position = pose.position;
        desc.rotation = pose.rotation;

        if(body.settings)
        {
            desc.type = body.settings->kinematic ? physics::BodyType::Kinematic : physics::BodyType::Dynamic;
            desc.mass = body.settings->mass;
            desc.gravityScale = body.settings->gravityScale;
            desc.linearDamping = body.settings->linearDamping;
            desc.angularDamping = body.settings->angularDamping;
            desc.continuousCollision = body.settings->continuousCollision;
        }

        if(known && body.isDynamic())
        {
            desc.linearVelocity = known->body.getLinearVelocity();
            desc.angularVelocity = known->body.getAngularVelocity();
        }

        body.body = m_world->createBody(desc);
    }

    bool PhysicsRunner::takeTransforms(float deltaTime)
    {
        bool hasNewStretch = false;

        for(SceneBody& body : m_bodies.bodies)
        {
            const bool wasMoved = !isUntouched(body);

            if((!wasMoved && !body.needsStop) || !body.body.isValid())
                continue;

            const Pose pose = getPose(body.entity);
            const bool isKinematic = body.settings && body.settings->kinematic;

            if(isKinematic)
                body.body.moveTo(pose.position, pose.rotation, deltaTime);
            else
                body.body.setTransform(pose.position, pose.rotation);

            body.needsStop = isKinematic && wasMoved;
            body.previous = pose;
            body.current = pose;
            rememberTransform(body);
            hasNewStretch |= !isNear(getStretch(body.entity), body.stretch);
        }

        return hasNewStretch;
    }

    Entity PhysicsRunner::findBodyEntity(Entity collider)
    {
        for(Entity entity = collider; entity.isValid(); entity = entity.getParent())
        {
            if(entity.get<components::RigidBody>())
                return entity;
        }

        return collider;
    }

    bool PhysicsRunner::isUntouched(const SceneBody& body)
    {
        if(!body.entity.isValid() || body.entity.getTransform() != body.knownTransform)
            return false;

        return !body.parent.isValid() || body.parent.getWorldMatrix() == body.knownParent;
    }

    void PhysicsRunner::rememberTransform(SceneBody& body)
    {
        body.knownTransform = body.entity.getTransform();
        body.knownParent = body.parent.getWorldMatrix();
    }

    void PhysicsRunner::write(SceneBody& body, const Pose& pose)
    {
        components::Transform& transform = body.entity.transform();

        if(!body.parent.isValid())
        {
            transform.position = pose.position;
            transform.rotation = pose.rotation;
            body.knownTransform = transform;
            return;
        }

        const math::Mat4 parent = body.parent.getWorldMatrix();

        if(math::determinant(math::Mat3(parent)) == 0.0f)
            return;

        transform.position = math::Vec3(math::inverse(parent) * math::Vec4(pose.position, 1.0f));
        transform.rotation = math::normalize(glm::conjugate(body.parent.getWorldRotation()) * pose.rotation);
        body.knownTransform = transform;
        body.knownParent = parent;
    }

    PhysicsRunner::Pose PhysicsRunner::getPose(Entity entity)
    {
        return {entity.getWorldPosition(), entity.getWorldRotation()};
    }

    PhysicsRunner::Pose PhysicsRunner::blend(const SceneBody& body, float stepFraction)
    {
        if(stepFraction >= 1.0f)
            return body.current;

        return {glm::mix(body.previous.position, body.current.position, stepFraction), glm::slerp(body.previous.rotation, body.current.rotation, stepFraction)};
    }

    math::Mat3 PhysicsRunner::getStretch(Entity entity)
    {
        constexpr float k_noise = 0.00001f;

        if(!entity.getParent().isValid())
            return math::Mat3(math::scale(math::identity(), entity.getTransform().scale));

        math::Mat3 stretch = math::Mat3(math::toMat4(glm::conjugate(entity.getWorldRotation()))) * math::Mat3(entity.getWorldMatrix());
        const float largest = std::max({math::length(stretch[0]), math::length(stretch[1]), math::length(stretch[2])});

        for(int column = 0; column < 3; ++column)
        {
            for(int row = 0; row < 3; ++row)
            {
                if(std::abs(stretch[column][row]) < largest * k_noise)
                    stretch[column][row] = 0.0f;
            }
        }

        return stretch;
    }

    bool PhysicsRunner::isNear(const math::Mat3& first, const math::Mat3& second)
    {
        constexpr float k_tolerance = 0.0001f;

        for(int column = 0; column < 3; ++column)
        {
            if(math::length(first[column] - second[column]) > k_tolerance * math::length(first[column]))
                return false;
        }

        return true;
    }

    physics::Shape PhysicsRunner::makeShape(const components::BoxCollider& collider, const math::Mat4& toBody)
    {
        const components::Transform part = components::Transform::fromMatrix(toBody);
        const math::Vec3 size = glm::abs(part.scale * collider.size);

        return {physics::Box{math::max(size, math::Vec3(k_minSize))}, math::Vec3(toBody * math::Vec4(collider.center, 1.0f)), part.rotation, collider.friction, collider.bounciness};
    }

    physics::Shape PhysicsRunner::makeShape(const components::SphereCollider& collider, const math::Mat4& toBody)
    {
        const math::Vec3 scale = glm::abs(components::Transform::fromMatrix(toBody).scale);
        const float radius = std::abs(collider.radius) * std::max({scale.x, scale.y, scale.z});

        return {physics::Sphere{std::max(radius, k_minSize)}, math::Vec3(toBody * math::Vec4(collider.center, 1.0f)), physics::Shape{}.rotation, collider.friction, collider.bounciness};
    }

    physics::Shape PhysicsRunner::makeShape(const components::CapsuleCollider& collider, const math::Mat4& toBody)
    {
        const components::Transform part = components::Transform::fromMatrix(toBody);
        const math::Vec3 scale = glm::abs(part.scale);
        const float radius = std::abs(collider.radius) * std::max(scale.x, scale.z);

        return {physics::Capsule{std::max(radius, k_minSize), std::abs(collider.height) * scale.y}, math::Vec3(toBody * math::Vec4(collider.center, 1.0f)), part.rotation, collider.friction, collider.bounciness};
    }
} //namespace vlx::engine

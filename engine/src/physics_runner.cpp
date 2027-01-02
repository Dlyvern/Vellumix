#include "engine/physics_runner.hpp"

#include "entity_name.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace vlx::engine
{
    bool PhysicsRunner::SceneBody::isMovedByPhysics() const
    {
        return character || (settings && !settings->kinematic);
    }

    const PhysicsRunner::ShapeList& PhysicsRunner::SceneBody::getShapesOf(const physics::Body& which) const
    {
        return which != body || solid.shapes.empty() ? area : solid;
    }

    PhysicsRunner::SceneBody* PhysicsRunner::BodyList::find(EntityId entity)
    {
        const uint32_t slot = entity.index < m_slotOfEntity.size() ? m_slotOfEntity[entity.index] : UINT32_MAX;
        return slot < m_slots.size() && m_slots[slot].entity.getId() == entity ? &m_slots[slot] : nullptr;
    }

    PhysicsRunner::SceneBody& PhysicsRunner::BodyList::get(uint32_t slot)
    {
        return m_slots[slot];
    }

    uint32_t PhysicsRunner::BodyList::add(SceneBody body)
    {
        const uint32_t entity = body.entity.getId().index;

        if(entity >= m_slotOfEntity.size())
            m_slotOfEntity.resize(entity + 1, UINT32_MAX);

        if(const uint32_t old = m_slotOfEntity[entity]; old != UINT32_MAX)
            remove(m_slots[old].entity.getId());

        const bool hasFreeSlot = !m_freeSlots.empty();
        const uint32_t slot = hasFreeSlot ? m_freeSlots.back() : static_cast<uint32_t>(m_slots.size());
        m_slotOfEntity[entity] = slot;

        if(hasFreeSlot)
        {
            m_freeSlots.pop_back();
            m_slots[slot] = std::move(body);
        }
        else
        {
            m_slots.push_back(std::move(body));
        }

        return slot;
    }

    void PhysicsRunner::BodyList::remove(EntityId entity)
    {
        const uint32_t slot = std::exchange(m_slotOfEntity[entity.index], UINT32_MAX);
        m_slots[slot].body.destroy();
        m_slots[slot].areaBody.destroy();
        m_slots[slot] = {};
        m_freeSlots.push_back(slot);
    }

    std::vector<PhysicsRunner::SceneBody>& PhysicsRunner::BodyList::getSlots()
    {
        return m_slots;
    }

    void PhysicsRunner::start(Scene& scene)
    {
        stop();
        m_scene = &scene;
        findChanges();
        updateBodies();
    }

    void PhysicsRunner::stop()
    {
        m_scene = nullptr;
        m_revision = 0;
        m_rigidBodies.clear();
        m_characters.clear();
        m_boxes.clear();
        m_spheres.clear();
        m_capsules.clear();
        m_ownerOfCollider.clear();
        m_changed.clear();
        m_bodies = {};
        m_slotOfBody.clear();
        m_moving.clear();
        m_nested.clear();
        m_touches = {};
        m_mustCollectNested = false;
        m_world.reset();
        m_maxBodies = 0;
    }

    void PhysicsRunner::step(float deltaTime)
    {
        m_touches.forgetChanges();

        if(!m_scene)
            return;

        findChanges();
        updateBodies();

        if(!m_world)
            return;

        takeTransforms(deltaTime);
        updateBodies();

        m_world->step(deltaTime);
        m_moving.clear();

        for(const uint32_t slot : m_nested)
            m_bodies.get(slot).previous = m_bodies.get(slot).current;

        for(const physics::Body& moved : m_world->getMovedBodies())
        {
            const uint32_t slot = m_slotOfBody[moved.getId().index];
            SceneBody& body = m_bodies.get(slot);

            if(!body.isMovedByPhysics() || moved != body.body)
                continue;

            body.previous = body.current;
            body.current = {body.character ? body.mover.getPosition() : moved.getPosition(), moved.getRotation()};

            const bool standsStill = body.character && body.current == body.previous;

            if(body.depth == 0 && !standsStill)
                m_moving.push_back(slot);
        }

        collectTouches();
        showExact();
    }

    std::span<const TouchChange> PhysicsRunner::getTouchChanges() const
    {
        return m_touches.getChanges();
    }

    void PhysicsRunner::collectTouches()
    {
        for(const physics::Touch& touch : m_world->getStartedTouches())
            m_touches.start(touch, findSide(touch.first, touch.firstShape), findSide(touch.second, touch.secondShape));

        for(const physics::TouchId id : m_world->getEndedTouches())
            m_touches.end(id);

        m_touches.endLost();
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
        for(const uint32_t slot : m_nested)
            m_bodies.get(slot).untouched = findUntouched(m_bodies.get(slot));

        for(const uint32_t slot : m_moving)
        {
            SceneBody& body = m_bodies.get(slot);
            write(body, blend(body, stepFraction), findUntouched(body));
        }

        for(const uint32_t slot : m_nested)
        {
            SceneBody& body = m_bodies.get(slot);
            write(body, blend(body, stepFraction), body.untouched);
        }
    }

    physics::Body PhysicsRunner::findBody(Entity entity)
    {
        if(!m_scene || entity.getScene() != m_scene || !entity.isValid())
            return {};

        if(!entity.get<components::RigidBody>() || entity.get<components::Character>())
            return {};

        const SceneBody* known = findUpdated(entity);
        return known ? known->body : physics::Body();
    }

    physics::Character PhysicsRunner::findCharacter(Entity entity)
    {
        if(!m_scene || entity.getScene() != m_scene || !entity.isValid() || !entity.get<components::Character>())
            return {};

        const SceneBody* known = findUpdated(entity);
        return known ? known->mover : physics::Character();
    }

    const PhysicsRunner::SceneBody* PhysicsRunner::findUpdated(Entity entity)
    {
        const SceneBody* known = m_bodies.find(entity.getId());
        const auto* character = entity.get<components::Character>();
        const auto* settings = entity.get<components::RigidBody>();

        if(known && known->body.isValid() && (character ? known->character == *character : !known->character && known->settings == *settings))
            return known;

        m_mustCollectNested |= updateBody(entity);
        return m_bodies.find(entity.getId());
    }

    std::optional<RayHit> PhysicsRunner::raycast(const Ray& ray)
    {
        if(!m_world)
            return {};

        const auto hit = m_world->raycast({ray.from, ray.direction, ray.distance, ray.radius}, leaveOut(ray.ignore));

        if(!hit)
            return {};

        const TouchList::Side side = findSide(hit->body, hit->shape);
        return RayHit{side.entity, side.part, hit->point, hit->normal, hit->distance};
    }

    std::vector<Entity> PhysicsRunner::findInSphere(const math::Vec3& center, float radius, Entity ignore)
    {
        if(!m_world)
            return {};

        struct Found
        {
            Entity entity;
            float distance{0.0f};
        };

        std::vector<Found> found;

        for(const physics::Body& body : m_world->findInSphere(center, radius, leaveOut(ignore)))
        {
            const Entity entity = findOwner(body).entity;
            found.push_back({entity, math::length(entity.getWorldPosition() - center)});
        }

        std::ranges::sort(found, {}, [](const Found& one) { return std::pair(one.distance, one.entity.getId().index); });

        std::vector<Entity> entities;
        entities.reserve(found.size());
        std::ranges::transform(found, std::back_inserter(entities), &Found::entity);
        return entities;
    }

    const PhysicsRunner::SceneBody& PhysicsRunner::findOwner(const physics::Body& body)
    {
        return m_bodies.get(m_slotOfBody[body.getId().index]);
    }

    TouchList::Side PhysicsRunner::findSide(const physics::Body& body, uint32_t shape)
    {
        const SceneBody& owner = findOwner(body);
        const Entity part = owner.getShapesOf(body).colliders[shape];
        return {owner.entity, part.isValid() ? part : owner.entity};
    }

    physics::BodyFilter PhysicsRunner::leaveOut(Entity ignored)
    {
        const Entity ignoredBody = ignored.isValid() ? findBodyEntity(ignored) : Entity();

        return [this, ignoredBody](const physics::Body& body)
        {
            const Entity entity = findOwner(body).entity;
            return entity.isValid() && entity != ignoredBody && !(ignoredBody.isValid() && entity.isInside(ignoredBody));
        };
    }

    void PhysicsRunner::findChanges()
    {
        const uint64_t known = std::exchange(m_revision, m_scene->getRevision());

        if(known != m_revision)
        {
            if(const auto changes = m_scene->getChangesSince(known))
                std::ranges::for_each(*changes, [this](const Scene::Change& change) { markTree(Entity(m_scene, change.entity)); });
            else
                markEverything();
        }

        findChanged(m_rigidBodies);
        findChanged(m_characters);
        findChanged(m_boxes);
        findChanged(m_spheres);
        findChanged(m_capsules);

        for(const SceneBody& body : m_bodies.getSlots())
        {
            if(std::ranges::any_of(body.links, [](const Link& link) { return !link.entity.isValid() || link.entity.getTransform() != link.transform; }))
                m_changed.push_back(body.entity);
        }
    }

    void PhysicsRunner::markTree(Entity entity)
    {
        const EntityId id = entity.getId();
        m_changed.push_back(entity);

        if(id.index < m_ownerOfCollider.size())
            m_changed.push_back(Entity(m_scene, m_ownerOfCollider[id.index]));

        if(isCollider(entity))
            m_changed.push_back(findBodyEntity(entity));

        entity.eachChild([this](Entity child) { markTree(child); });
    }

    void PhysicsRunner::markEverything()
    {
        for(const SceneBody& body : m_bodies.getSlots())
            m_changed.push_back(body.entity);

        m_rigidBodies.clear();
        m_characters.clear();
        m_boxes.clear();
        m_spheres.clear();
        m_capsules.clear();
    }

    template<typename Component>
    void PhysicsRunner::findChanged(std::vector<Known<Component>>& known)
    {
        size_t index = 0;

        m_scene->each<Component>([&](Entity entity, const Component& component)
        {
            if(index == known.size())
                known.push_back({});

            if(Known<Component>& before = known[index++]; before.entity != entity.getId() || before.value != component)
            {
                before = {entity.getId(), component};
                m_changed.push_back(findBodyEntity(entity));
            }
        });

        known.resize(index);
    }

    void PhysicsRunner::updateBodies()
    {
        std::ranges::sort(m_changed, {}, [](const Entity& entity) { return std::pair(entity.getId().index, entity.getId().generation); });
        m_changed.erase(std::ranges::unique(m_changed).begin(), m_changed.end());

        for(const Entity& entity : m_changed)
            m_mustCollectNested |= updateBody(entity);

        m_changed.clear();

        if(std::exchange(m_mustCollectNested, false))
            collectNested();
    }

    bool PhysicsRunner::updateBody(Entity entity)
    {
        SceneBody* known = m_bodies.find(entity.getId());
        const bool wasMoved = known && known->isMovedByPhysics();
        const bool isBody = ownsColliders(entity) || (isCollider(entity) && findBodyEntity(entity) == entity);

        if(!isBody)
        {
            if(known)
                m_bodies.remove(entity.getId());

            return wasMoved;
        }

        SceneBody body = describe(entity, known);

        if(known && known->settings == body.settings && known->character == body.character && known->solid.shapes == body.solid.shapes && known->area.shapes == body.area.shapes)
        {
            known->parent = body.parent;
            known->solid = std::move(body.solid);
            known->area = std::move(body.area);
            known->links = std::move(body.links);
            known->stretch = body.stretch;
            return wasMoved;
        }

        makeRoom();

        if(!m_world)
            return wasMoved;

        createBody(body, known);
        const bool isMoved = body.isMovedByPhysics();

        if(known)
            m_bodies.remove(entity.getId());

        rememberSlot(m_bodies.add(std::move(body)));
        return wasMoved || isMoved;
    }

    PhysicsRunner::SceneBody PhysicsRunner::describe(Entity entity, const SceneBody* known)
    {
        SceneBody body;
        body.entity = entity;
        body.parent = entity.getParent();
        body.stretch = getStretch(entity);

        if(known && isNear(known->stretch, body.stretch))
            body.stretch = known->stretch;

        if(const auto* character = entity.get<components::Character>())
        {
            body.character = *character;
            body.solid.shapes.push_back(makeShape(components::CapsuleCollider{.center = character->center, .radius = character->radius, .height = character->height}, math::Mat4(body.stretch)));
            body.solid.colliders.push_back(entity);
        }
        else if(const auto* settings = entity.get<components::RigidBody>())
        {
            body.settings = *settings;
        }

        collectShapes(body, entity, math::Mat4(body.stretch));
        return body;
    }

    bool PhysicsRunner::collectShapes(SceneBody& body, Entity entity, const math::Mat4& toBody)
    {
        const bool hasBox = addShape<components::BoxCollider>(body, entity, toBody);
        const bool hasSphere = addShape<components::SphereCollider>(body, entity, toBody);
        const bool hasCapsule = addShape<components::CapsuleCollider>(body, entity, toBody);
        bool hasShapes = hasBox || hasSphere || hasCapsule;

        if(!body.settings && !body.character)
            return hasShapes;

        entity.eachChild([&](Entity child)
        {
            if(ownsColliders(child))
                return;

            const size_t link = body.links.size();
            body.links.push_back({child, child.getTransform()});

            if(collectShapes(body, child, toBody * child.getTransform().matrix()))
                hasShapes = true;
            else
                body.links.resize(link);
        });

        return hasShapes;
    }

    template<typename Collider>
    bool PhysicsRunner::addShape(SceneBody& body, Entity entity, const math::Mat4& toBody)
    {
        const auto* collider = entity.get<Collider>();

        if(!collider)
            return false;

        const uint32_t index = entity.getId().index;

        if(index >= m_ownerOfCollider.size())
            m_ownerOfCollider.resize(index + 1);

        m_ownerOfCollider[index] = body.entity.getId();

        ShapeList& list = collider->trigger ? body.area : body.solid;
        list.shapes.push_back(makeShape(*collider, toBody));
        list.colliders.push_back(entity);
        return true;
    }

    void PhysicsRunner::rememberSlot(uint32_t slot)
    {
        for(const physics::Body& body : {m_bodies.get(slot).body, m_bodies.get(slot).areaBody})
        {
            if(!body.isValid())
                continue;

            const uint32_t index = body.getId().index;

            if(index >= m_slotOfBody.size())
                m_slotOfBody.resize(index + 1);

            m_slotOfBody[index] = slot;
        }
    }

    void PhysicsRunner::makeRoom()
    {
        constexpr uint32_t k_bodiesOfObject = 2;

        if(m_world && m_world->getBodyCount() + k_bodiesOfObject <= m_maxBodies)
            return;

        physics::WorldDesc desc;
        desc.maxBodies = std::max(desc.maxBodies, m_maxBodies * 2);
        std::unique_ptr<physics::World> larger = physics::World::create(desc);

        if(!larger)
            return;

        m_maxBodies = desc.maxBodies;
        std::swap(m_world, larger);
        m_touches.loseAll();

        for(uint32_t slot = 0; slot < m_bodies.getSlots().size(); ++slot)
        {
            SceneBody& body = m_bodies.get(slot);

            if(!body.body.isValid())
                continue;

            addToWorld(body, body.body, body.mover);
            rememberSlot(slot);
        }
    }

    void PhysicsRunner::collectNested()
    {
        m_nested.clear();

        for(uint32_t slot = 0; slot < m_bodies.getSlots().size(); ++slot)
        {
            SceneBody& body = m_bodies.get(slot);
            body.depth = 0;

            if(!body.isMovedByPhysics() || !body.body.isValid())
                continue;

            for(Entity parent = body.parent; parent.isValid(); parent = parent.getParent())
            {
                const SceneBody* above = m_bodies.find(parent.getId());
                body.depth += above && above->isMovedByPhysics() ? 1 : 0;
            }

            if(body.depth > 0)
                m_nested.push_back(slot);
        }

        std::ranges::sort(m_nested, {}, [this](uint32_t slot) { return m_bodies.get(slot).depth; });
    }

    void PhysicsRunner::createBody(SceneBody& body, const SceneBody* known)
    {
        const Pose pose = getPose(body.entity);
        body.previous = pose;
        body.current = pose;
        rememberTransform(body);

        const Untouched untouched = known && known->parent == body.parent ? findUntouched(*known) : Untouched();

        if(untouched.position)
        {
            body.previous.position = known->previous.position;
            body.current.position = known->current.position;
        }

        if(untouched.rotation)
        {
            body.previous.rotation = known->previous.rotation;
            body.current.rotation = known->current.rotation;
        }

        if(body.solid.shapes.empty() && body.area.shapes.empty())
        {
            VLX_WARN("{} has a Rigid Body but no collider, so physics leaves it alone", getNameForLog(body.entity));
            return;
        }

        addToWorld(body, known ? known->body : physics::Body(), known ? known->mover : physics::Character());
    }

    void PhysicsRunner::addToWorld(SceneBody& body, physics::Body knownBody, physics::Character knownMover)
    {
        if(body.character)
        {
            body.mover = addCharacter(body, knownMover);
            body.body = body.mover.getBody();
            body.current.rotation = body.body.getRotation();
        }
        else
        {
            body.body = addBody(body, knownBody);
        }

        body.areaBody = {};

        if(body.solid.shapes.empty() || body.area.shapes.empty())
            return;

        physics::BodyDesc area;
        area.type = body.settings || body.character ? physics::BodyType::Kinematic : physics::BodyType::Static;
        area.shapes = body.area.shapes;
        area.position = body.current.position;
        area.rotation = body.current.rotation;
        area.isTrigger = true;
        body.areaBody = m_world->createBody(area);
        body.areaPose = body.current;
    }

    physics::Character PhysicsRunner::addCharacter(const SceneBody& body, const physics::Character& known)
    {
        const components::Character& settings = *body.character;
        const physics::Shape& capsule = body.solid.shapes.front();

        physics::CharacterDesc desc;
        desc.capsule = std::get<physics::Capsule>(capsule.geometry);
        desc.center = capsule.position;
        desc.parts.assign(std::next(body.solid.shapes.begin()), body.solid.shapes.end());
        desc.position = body.current.position;
        desc.rotation = body.current.rotation;
        desc.velocity = known.getVelocity();
        desc.isOnGround = known.isOnGround();
        desc.steepestSlope = math::radians(settings.steepestSlope);
        desc.stepHeight = settings.stepHeight;
        desc.mass = settings.mass;
        desc.strength = settings.strength;
        desc.gravityScale = settings.gravityScale;
        desc.filter = leaveOut(body.entity);

        physics::Character character = m_world->createCharacter(desc);
        character.walk(known.getWalkVelocity());
        return character;
    }

    physics::Body PhysicsRunner::addBody(const SceneBody& body, const physics::Body& known)
    {
        const bool isSolid = !body.solid.shapes.empty();

        physics::BodyDesc desc;
        desc.shapes = isSolid ? body.solid.shapes : body.area.shapes;
        desc.position = body.current.position;
        desc.rotation = body.current.rotation;
        desc.isTrigger = !isSolid;

        if(body.settings)
        {
            desc.type = body.settings->kinematic ? physics::BodyType::Kinematic : physics::BodyType::Dynamic;
            desc.mass = body.settings->mass;
            desc.gravityScale = body.settings->gravityScale;
            desc.linearDamping = body.settings->linearDamping;
            desc.angularDamping = body.settings->angularDamping;
            desc.continuousCollision = body.settings->continuousCollision;
            desc.locksRotation = body.settings->lockRotation;
        }

        if(known.isValid() && body.isMovedByPhysics())
        {
            desc.linearVelocity = known.getLinearVelocity();
            desc.angularVelocity = known.getAngularVelocity();
        }

        return m_world->createBody(desc);
    }

    void PhysicsRunner::takeTransforms(float deltaTime)
    {
        for(SceneBody& body : m_bodies.getSlots())
        {
            if(!body.body.isValid())
                continue;

            const bool wasMoved = !isUntouched(body);

            if(!wasMoved && !body.needsStop)
            {
                moveArea(body, deltaTime);
                continue;
            }

            Pose pose = getPose(body.entity);
            const bool isKinematic = body.settings && body.settings->kinematic;

            if(body.character)
            {
                if(!findUntouched(body).position)
                    body.mover.setPosition(pose.position);

                body.mover.setRotation(pose.rotation);
                pose.rotation = body.body.getRotation();
                body.areaBody.setTransform(pose.position, pose.rotation);
            }
            else if(isKinematic)
            {
                body.body.moveTo(pose.position, pose.rotation, deltaTime);
                body.areaBody.moveTo(pose.position, pose.rotation, deltaTime);
            }
            else
            {
                body.body.setTransform(pose.position, pose.rotation);
                body.areaBody.setTransform(pose.position, pose.rotation);
            }

            body.needsStop = isKinematic && wasMoved;
            body.previous = pose;
            body.current = pose;
            body.areaPose = pose;
            rememberTransform(body);
            moveArea(body, deltaTime);

            if(!isNear(getStretch(body.entity), body.stretch))
                m_changed.push_back(body.entity);
        }
    }

    void PhysicsRunner::moveArea(SceneBody& body, float deltaTime)
    {
        if(!body.isMovedByPhysics() || !body.areaBody.isValid())
            return;

        const math::Vec3 velocity = body.character ? body.mover.getVelocity() : body.body.getLinearVelocity();
        const Pose target{body.current.position + velocity * deltaTime, body.current.rotation};
        const bool moves = target != body.areaPose;

        if(!moves && !body.areaNeedsStop)
            return;

        body.areaBody.moveTo(target.position, target.rotation, deltaTime);
        body.areaPose = target;
        body.areaNeedsStop = moves;
    }

    bool PhysicsRunner::isCollider(Entity entity)
    {
        return entity.get<components::BoxCollider>() || entity.get<components::SphereCollider>() || entity.get<components::CapsuleCollider>();
    }

    bool PhysicsRunner::ownsColliders(Entity entity)
    {
        return entity.get<components::RigidBody>() || entity.get<components::Character>();
    }

    Entity PhysicsRunner::findBodyEntity(Entity collider)
    {
        for(Entity entity = collider; entity.isValid(); entity = entity.getParent())
        {
            if(ownsColliders(entity))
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

    PhysicsRunner::Untouched PhysicsRunner::findUntouched(const SceneBody& body)
    {
        if(!body.entity.isValid() || (body.parent.isValid() && body.parent.getWorldMatrix() != body.knownParent))
            return {};

        const components::Transform& transform = body.entity.getTransform();
        return {transform.position == body.knownTransform.position, transform.rotation == body.knownTransform.rotation};
    }

    void PhysicsRunner::rememberTransform(SceneBody& body)
    {
        body.knownTransform = body.entity.getTransform();
        body.knownParent = body.parent.getWorldMatrix();
    }

    void PhysicsRunner::write(SceneBody& body, const Pose& pose, Untouched untouched)
    {
        if(body.character)
            untouched.rotation = false;

        if(!untouched.position && !untouched.rotation)
            return;

        Pose local = pose;

        if(body.parent.isValid())
        {
            const math::Mat4 parent = body.parent.getWorldMatrix();

            if(math::determinant(math::Mat3(parent)) == 0.0f)
                return;

            local.position = math::Vec3(math::inverse(parent) * math::Vec4(pose.position, 1.0f));
            local.rotation = math::normalize(glm::conjugate(body.parent.getWorldRotation()) * pose.rotation);
            body.knownParent = parent;
        }

        components::Transform& transform = body.entity.transform();

        if(untouched.position)
        {
            transform.position = local.position;
            body.knownTransform.position = local.position;
        }

        if(untouched.rotation)
        {
            transform.rotation = local.rotation;
            body.knownTransform.rotation = local.rotation;
        }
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

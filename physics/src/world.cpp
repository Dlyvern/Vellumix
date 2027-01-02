#include "vellumix/physics/world.hpp"

#include "jolt_library.hpp"
#include "jolt_math.hpp"
#include "jolt_shape.hpp"
#include "world_impl.hpp"

#include "vellumix/core/log.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <thread>
#include <utility>

namespace vlx::physics
{
    namespace
    {
        constexpr uint32_t k_maxThreads = 16;
        constexpr uint32_t k_bodyPairsPerContact = 2;
        constexpr uint64_t k_extraStepMemory = 16 * 1024 * 1024;
        constexpr float k_allowedOverlap = 0.005f;
        constexpr float k_touchDistance = 0.05f;

        uint32_t chooseThreadCount(uint32_t wanted)
        {
            const uint32_t available = std::max(std::thread::hardware_concurrency(), 1u);
            return std::min(wanted == WorldDesc::k_automaticThreads ? available - available / 4 : wanted, k_maxThreads);
        }

        uint32_t getStepMemorySize(uint32_t maxContacts)
        {
            const uint64_t contactSize = JPH::ContactConstraintManager::cMaxConstraintSize + sizeof(uint32_t);
            return uint32_t(std::min<uint64_t>(maxContacts * contactSize + k_extraStepMemory, std::numeric_limits<uint32_t>::max()));
        }
    } //namespace

    World::Impl::Impl(const WorldDesc& desc)
        : stepMemory(getStepMemorySize(desc.maxContacts)), jobs(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, int(chooseThreadCount(desc.threadCount)) - 1), substeps(std::max(desc.substeps, 1u))
    {
        system.Init(desc.maxBodies, 0, desc.maxContacts * k_bodyPairsPerContact, desc.maxContacts, layerTrees, layerTreeFilter, layerPairFilter);
        system.SetGravity(toJolt(desc.gravity));

        JPH::PhysicsSettings settings;
        settings.mPenetrationSlop = k_allowedOverlap;
        system.SetPhysicsSettings(settings);
        system.SetContactListener(&touches);

        system.SetCombineFriction([](const JPH::Body& first, const JPH::SubShapeID& firstPart, const JPH::Body& second, const JPH::SubShapeID& secondPart)
        {
            return std::sqrt(getSurface(first, firstPart).friction * getSurface(second, secondPart).friction);
        });

        system.SetCombineRestitution([](const JPH::Body& first, const JPH::SubShapeID& firstPart, const JPH::Body& second, const JPH::SubShapeID& secondPart)
        {
            return std::max(getSurface(first, firstPart).restitution, getSurface(second, secondPart).restitution);
        });
    }

    JPH::Body* World::Impl::find(const Body& body)
    {
        const BodySlot* slot = body.m_world ? body.m_world->m_impl->bodies.get(body.m_id) : nullptr;
        return slot ? slot->body : nullptr;
    }

    JPH::Body* World::Impl::findDynamic(const Body& body)
    {
        JPH::Body* found = find(body);
        return found && found->IsDynamic() ? found : nullptr;
    }

    CharacterMover* World::Impl::find(const Character& character)
    {
        const std::unique_ptr<CharacterMover>* mover = character.m_world ? character.m_world->m_impl->characters.get(character.m_id) : nullptr;
        return mover ? mover->get() : nullptr;
    }

    BodyId World::Impl::getId(const JPH::Body& body)
    {
        const uint64_t packed = body.GetUserData();
        return {uint32_t(packed), uint32_t(packed >> 32)};
    }

    Body World::Impl::getHandle(World& world, const JPH::Body& body)
    {
        return Body(&world, getId(body));
    }

    JPH::Vec3 World::Impl::getPointVelocity(const JPH::Body& body, JPH::Vec3Arg point) const
    {
        const std::unique_ptr<CharacterMover>* mover = characters.get(bodies.get(getId(body))->character);
        return mover ? (*mover)->getVelocity() : body.GetPointVelocity(point);
    }

    void World::Impl::wake(const JPH::Body& body)
    {
        if(body.IsInBroadPhase())
            system.GetBodyInterfaceNoLock().ActivateBody(body.GetID());
    }

    void World::Impl::wakeTouching(const JPH::Body& body)
    {
        if(!body.IsInBroadPhase())
            return;

        JPH::AABox bounds = body.GetWorldSpaceBounds();
        bounds.ExpandBy(JPH::Vec3::sReplicate(k_touchDistance));

        system.GetBodyInterfaceNoLock().ActivateBodiesInAABox(bounds, JPH::SpecifiedBroadPhaseLayerFilter(k_movingTree), JPH::ObjectLayerFilter());
    }

    void World::Impl::destroy(BodyId id)
    {
        const BodySlot* slot = bodies.get(id);

        if(!slot)
            return;

        const JPH::Body& body = *slot->body;
        const JPH::BodyID joltId = body.GetID();
        JPH::BodyInterface& joltBodies = system.GetBodyInterfaceNoLock();

        if(body.IsInBroadPhase())
        {
            wakeTouching(body);
            joltBodies.RemoveBody(joltId);
            touches.noticeDestroyedBody();
        }

        characters.remove(slot->character);
        joltBodies.DestroyBody(joltId);
        bodies.remove(id);
    }

    void World::Impl::addNewBodies()
    {
        std::vector<JPH::BodyID> ids;
        ids.reserve(newBodies.size());

        for(const BodyId id : newBodies)
        {
            if(const BodySlot* slot = bodies.get(id))
                ids.push_back(slot->body->GetID());
        }

        newBodies.clear();

        if(ids.empty())
            return;

        JPH::BodyInterface& joltBodies = system.GetBodyInterfaceNoLock();
        const JPH::BodyInterface::AddState state = joltBodies.AddBodiesPrepare(ids.data(), int(ids.size()));
        joltBodies.AddBodiesFinalize(ids.data(), int(ids.size()), state, JPH::EActivation::Activate);

        for(const JPH::BodyID& id : ids)
        {
            const JPH::Body& body = *system.GetBodyLockInterfaceNoLock().TryGetBody(id);

            if(body.IsStatic() && body.IsSensor())
                wakeTouching(body);
        }
    }

    void World::Impl::collectMovedBodies(World& world)
    {
        const JPH::BodyID* ids = system.GetActiveBodiesUnsafe(JPH::EBodyType::RigidBody);
        const uint32_t count = system.GetNumActiveBodies(JPH::EBodyType::RigidBody);

        for(uint32_t i = 0; i < count; ++i)
        {
            const BodyId id = getId(*system.GetBodyLockInterfaceNoLock().TryGetBody(ids[i]));
            BodySlot& slot = *bodies.get(id);

            if(std::exchange(slot.movedInStep, stepCount) != stepCount)
                movedBodies.push_back(Body(&world, id));
        }
    }

    void World::Impl::moveCharacters(float deltaTime)
    {
        characters.forEach([&](const std::unique_ptr<CharacterMover>& mover)
        {
            const JPH::Body& body = mover->getBody();

            if(mover->update(deltaTime, stepMemory) || !body.GetLinearVelocity().IsNearZero())
                placeBody(*mover);

            system.GetBodyInterfaceNoLock().SetLinearVelocity(body.GetID(), mover->findCarryingVelocity());
            mover->reportTouches(touches);
        });
    }

    void World::Impl::placeBody(const CharacterMover& mover)
    {
        const JPH::Body& body = mover.getBody();
        wakeTouching(body);
        system.GetBodyInterfaceNoLock().SetPositionAndRotation(body.GetID(), mover.getPosition(), mover.getRotation(), JPH::EActivation::DontActivate);
    }

    std::unique_ptr<World> World::create(const WorldDesc& desc)
    {
        if(desc.maxBodies == 0 || desc.maxBodies > JPH::PhysicsSystem::cMaxBodiesLimit)
        {
            VLX_ERROR("Physics can hold 1 to {} bodies, not {}", JPH::PhysicsSystem::cMaxBodiesLimit, desc.maxBodies);
            return nullptr;
        }

        if(desc.maxContacts == 0 || desc.maxContacts > JPH::PhysicsSystem::cMaxContactConstraintsLimit)
        {
            VLX_ERROR("Physics can hold 1 to {} contacts, not {}", JPH::PhysicsSystem::cMaxContactConstraintsLimit, desc.maxContacts);
            return nullptr;
        }

        JoltLibrary::start();

        return std::unique_ptr<World>(new World(std::make_unique<Impl>(desc)));
    }

    World::World(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }

    World::~World() = default;

    Body World::createBody(const BodyDesc& desc)
    {
        const JPH::ShapeRefC shape = createJoltShape(desc.shapes);

        if(!shape)
            return {};

        if(desc.type == BodyType::Dynamic && !(desc.mass > 0.0f))
        {
            VLX_ERROR("A dynamic body needs a mass above 0, got {}", desc.mass);
            return {};
        }

        const bool isStatic = desc.type == BodyType::Static;
        const JPH::EMotionType motion = isStatic ? JPH::EMotionType::Static : desc.type == BodyType::Kinematic ? JPH::EMotionType::Kinematic : JPH::EMotionType::Dynamic;

        JPH::BodyCreationSettings settings(shape, toJolt(desc.position), toJolt(desc.rotation), motion, isStatic ? k_staticLayer : k_movingLayer);
        settings.mIsSensor = desc.isTrigger;
        settings.mUseManifoldReduction = desc.shapes.size() == 1;

        if(!isStatic)
        {
            settings.mLinearVelocity = toJolt(desc.linearVelocity);
            settings.mAngularVelocity = toJolt(desc.angularVelocity);
            settings.mLinearDamping = desc.linearDamping;
            settings.mAngularDamping = desc.angularDamping;
            settings.mGravityFactor = desc.gravityScale;
            settings.mAllowSleeping = desc.canSleep;
            settings.mMotionQuality = desc.continuousCollision ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete;
            settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
            settings.mMassPropertiesOverride.mMass = desc.mass;

            if(desc.locksRotation && desc.type == BodyType::Dynamic)
                settings.mAllowedDOFs = JPH::EAllowedDOFs::TranslationX | JPH::EAllowedDOFs::TranslationY | JPH::EAllowedDOFs::TranslationZ;
        }

        JPH::Body* body = m_impl->system.GetBodyInterfaceNoLock().CreateBody(settings);

        if(!body)
        {
            VLX_ERROR("Physics is full with {} bodies, raise WorldDesc::maxBodies", getBodyCount());
            return {};
        }

        const BodyId id = m_impl->bodies.add({body});
        body->SetUserData(uint64_t{id.generation} << 32 | id.index);
        m_impl->newBodies.push_back(id);

        return Body(this, id);
    }

    Character World::createCharacter(const CharacterDesc& desc)
    {
        const math::Vec3 gap(0.0f, CharacterMover::k_gap, 0.0f);

        BodyDesc presence;
        presence.type = BodyType::Kinematic;
        presence.shapes.push_back({desc.capsule, desc.center + gap});
        presence.shapes.insert(presence.shapes.end(), desc.parts.begin(), desc.parts.end());
        presence.position = desc.position;
        presence.canSleep = false;

        const Body body = createBody(presence);

        if(!body.isValid())
            return {};

        const CharacterId id = m_impl->characters.add(std::make_unique<CharacterMover>(*this, m_impl->system, desc, *Impl::find(body)));
        m_impl->bodies.get(body.getId())->character = id;
        m_impl->placeBody(**m_impl->characters.get(id));
        return Character(this, id);
    }

    void World::step(float deltaTime)
    {
        m_impl->movedBodies.clear();
        m_impl->touches.beginStep(*this, deltaTime / float(m_impl->substeps));

        if(!(deltaTime > 0.0f))
            return;

        ++m_impl->stepCount;
        m_impl->addNewBodies();
        m_impl->collectMovedBodies(*this);

        const JPH::EPhysicsUpdateError error = m_impl->system.Update(deltaTime, int(m_impl->substeps), &m_impl->stepMemory, &m_impl->jobs);

        m_impl->collectMovedBodies(*this);
        m_impl->touches.finishStep();
        m_impl->moveCharacters(deltaTime);

        if(error != JPH::EPhysicsUpdateError::None && !std::exchange(m_impl->isFull, true))
            VLX_WARN("Physics has no room for more contacts, bodies can fall through each other. Raise WorldDesc::maxContacts");
    }

    std::span<const Body> World::getMovedBodies() const
    {
        return m_impl->movedBodies;
    }

    std::span<const Touch> World::getStartedTouches() const
    {
        return m_impl->touches.getStarted();
    }

    std::span<const TouchId> World::getEndedTouches() const
    {
        return m_impl->touches.getEnded();
    }

    math::Vec3 World::getGravity() const
    {
        return fromJolt(m_impl->system.GetGravity());
    }

    void World::setGravity(const math::Vec3& gravity)
    {
        m_impl->system.SetGravity(toJolt(gravity));
    }

    uint32_t World::getBodyCount() const
    {
        return m_impl->bodies.getCount();
    }

    uint32_t World::getAwakeBodyCount() const
    {
        return m_impl->system.GetNumActiveBodies(JPH::EBodyType::RigidBody);
    }

    uint32_t World::getThreadCount() const
    {
        return uint32_t(m_impl->jobs.GetMaxConcurrency());
    }
} //namespace vlx::physics

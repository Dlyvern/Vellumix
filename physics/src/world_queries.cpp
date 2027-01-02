#include "jolt_math.hpp"
#include "jolt_shape.hpp"
#include "world_impl.hpp"

#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>

#include <optional>
#include <vector>

namespace vlx::physics
{
    class World::Impl::QueryFilter final : public JPH::BodyFilter
    {
    public:
        QueryFilter(World& world, const physics::BodyFilter& filter) : m_world(world), m_filter(filter)
        {

        }

        bool ShouldCollideLocked(const JPH::Body& body) const override
        {
            return !body.IsSensor() && (!m_filter || m_filter(getHandle(m_world, body)));
        }

    private:
        World& m_world;
        const physics::BodyFilter& m_filter;
    };

    class FirstTouch final : public JPH::CastShapeCollector
    {
    public:
        void AddHit(const JPH::ShapeCastResult& hit) override
        {
            const bool touchedAtStart = hit.mFraction <= 0.0f;

            if(touchedAtStart || hit.mFraction >= GetEarlyOutFraction())
                return;

            UpdateEarlyOutFraction(hit.mFraction);
            m_hit = hit;
        }

        const std::optional<JPH::ShapeCastResult>& getHit() const
        {
            return m_hit;
        }

    private:
        std::optional<JPH::ShapeCastResult> m_hit;
    };

    class TouchedBodies final : public JPH::CollideShapeCollector
    {
    public:
        void AddHit(const JPH::CollideShapeResult& hit) override
        {
            if(m_bodies.empty() || m_bodies.back() != hit.mBodyID2)
                m_bodies.push_back(hit.mBodyID2);
        }

        const std::vector<JPH::BodyID>& getBodies() const
        {
            return m_bodies;
        }

    private:
        std::vector<JPH::BodyID> m_bodies;
    };

    std::optional<RayHit> World::raycast(const Ray& ray, const BodyFilter& filter)
    {
        const float length = math::length(ray.direction);

        if(!(length > 0.0f) || !(ray.distance > 0.0f))
            return {};

        m_impl->addNewBodies();

        const Impl::QueryFilter bodyFilter(*this, filter);
        const JPH::NarrowPhaseQuery& query = m_impl->system.GetNarrowPhaseQueryNoLock();
        const JPH::BodyLockInterface& bodies = m_impl->system.GetBodyLockInterfaceNoLock();
        const JPH::Vec3 from = toJolt(ray.from);
        const JPH::Vec3 way = toJolt(ray.direction / length * ray.distance);

        if(ray.radius > 0.0f)
        {
            JPH::SphereShape sphere(ray.radius);
            sphere.SetEmbedded();

            const JPH::RShapeCast cast = JPH::RShapeCast::sFromWorldTransform(&sphere, JPH::Vec3::sReplicate(1.0f), JPH::RMat44::sTranslation(from), way);
            FirstTouch touch;
            query.CastShape(cast, JPH::ShapeCastSettings(), from, touch, {}, {}, bodyFilter);

            if(!touch.getHit())
                return {};

            const JPH::ShapeCastResult& hit = *touch.getHit();
            const JPH::Body& body = *bodies.TryGetBody(hit.mBodyID2);
            const JPH::Vec3 normal = -hit.mPenetrationAxis.NormalizedOr(way.Normalized());
            return RayHit{Body(this, Impl::getId(body)), getShapeIndex(body, hit.mSubShapeID2), fromJolt(from + hit.mContactPointOn2), fromJolt(normal), hit.mFraction * ray.distance};
        }

        JPH::RayCastSettings settings;
        settings.mTreatConvexAsSolid = false;

        const JPH::RRayCast cast(from, way);
        JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> closest;
        query.CastRay(cast, settings, closest, {}, {}, bodyFilter);

        if(!closest.HadHit())
            return {};

        const JPH::RayCastResult& hit = closest.mHit;
        const JPH::Body& body = *bodies.TryGetBody(hit.mBodyID);
        const JPH::Vec3 point = cast.GetPointOnRay(hit.mFraction);
        return RayHit{Body(this, Impl::getId(body)), getShapeIndex(body, hit.mSubShapeID2), fromJolt(point), fromJolt(body.GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, point)), hit.mFraction * ray.distance};
    }

    std::vector<Body> World::findInSphere(const math::Vec3& center, float radius, const BodyFilter& filter)
    {
        if(!(radius > 0.0f))
            return {};

        m_impl->addNewBodies();

        JPH::SphereShape sphere(radius);
        sphere.SetEmbedded();

        const Impl::QueryFilter bodyFilter(*this, filter);
        const JPH::Vec3 place = toJolt(center);
        TouchedBodies touched;
        m_impl->system.GetNarrowPhaseQueryNoLock().CollideShape(&sphere, JPH::Vec3::sReplicate(1.0f), JPH::RMat44::sTranslation(place), JPH::CollideShapeSettings(), place, touched, {}, {}, bodyFilter);

        std::vector<Body> found;
        found.reserve(touched.getBodies().size());

        for(const JPH::BodyID& id : touched.getBodies())
            found.push_back(Body(this, Impl::getId(*m_impl->system.GetBodyLockInterfaceNoLock().TryGetBody(id))));

        return found;
    }
} //namespace vlx::physics

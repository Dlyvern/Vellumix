#ifndef VLX_PHYSICS_WORLD_HPP
#define VLX_PHYSICS_WORLD_HPP

#include "vellumix/physics/body.hpp"
#include "vellumix/physics/character.hpp"
#include "vellumix/physics/ray.hpp"
#include "vellumix/physics/touch.hpp"

#include "vellumix/math/math.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace vlx::physics
{
    struct WorldDesc
    {
        static constexpr uint32_t k_automaticThreads = 0;

        math::Vec3 gravity{0.0f, -9.81f, 0.0f};
        uint32_t substeps{2};
        uint32_t maxBodies{65536};
        uint32_t maxContacts{65536};
        uint32_t threadCount{k_automaticThreads};
    };

    class World
    {
    public:
        static std::unique_ptr<World> create(const WorldDesc& desc = {});
        ~World();
        World(const World&) = delete;
        World& operator=(const World&) = delete;

        Body createBody(const BodyDesc& desc);
        Character createCharacter(const CharacterDesc& desc);

        void step(float deltaTime);

        std::span<const Body> getMovedBodies() const;
        std::span<const Touch> getStartedTouches() const;
        std::span<const TouchId> getEndedTouches() const;

        std::optional<RayHit> raycast(const Ray& ray, const BodyFilter& filter = {});
        std::vector<Body> findInSphere(const math::Vec3& center, float radius, const BodyFilter& filter = {});

        math::Vec3 getGravity() const;
        void setGravity(const math::Vec3& gravity);

        uint32_t getBodyCount() const;
        uint32_t getAwakeBodyCount() const;
        uint32_t getThreadCount() const;

    private:
        friend class Body;
        friend class Character;
        friend class CharacterMover;
        friend class SolidBodies;
        friend class TouchTracker;

        struct Impl;
        explicit World(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };
} //namespace vlx::physics

#endif //VLX_PHYSICS_WORLD_HPP

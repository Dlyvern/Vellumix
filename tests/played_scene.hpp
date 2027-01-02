#ifndef VLX_TESTS_PLAYED_SCENE_HPP
#define VLX_TESTS_PLAYED_SCENE_HPP

#include "test_input.hpp"

#include "engine/collision.hpp"
#include "engine/components/physics.hpp"
#include "engine/components/scripts.hpp"
#include "engine/input/input_map.hpp"
#include "engine/scene.hpp"
#include "engine/script/script.hpp"
#include "engine/script/script_registry.hpp"
#include "engine/simulation.hpp"

#include <cmath>
#include <functional>
#include <utility>

namespace vlx::tests
{
    using engine::Entity;
    using engine::Scene;
    using engine::components::BoxCollider;
    using engine::components::CapsuleCollider;
    using engine::components::Character;
    using engine::components::RigidBody;
    using engine::components::Scripts;
    using engine::components::SphereCollider;

    class Actor : public engine::script::Script
    {
    public:
        using Function = std::function<void(Actor& actor)>;
        using HitFunction = std::function<void(Actor& actor, const engine::Collision& hit)>;
        using EntityFunction = std::function<void(Actor& actor, Entity other)>;

        struct Functions
        {
            Function onStart;
            Function onFixedUpdate;
            Function onUpdate;
            HitFunction onCollisionStart;
            EntityFunction onCollisionEnd;
            EntityFunction onTriggerEnter;
            EntityFunction onTriggerLeave;
        };

        using Script::body;
        using Script::character;
        using Script::entity;
        using Script::physics;
        using Script::scene;

        void onStart() override { call(s_functions.onStart); }
        void onFixedUpdate(float) override { call(s_functions.onFixedUpdate); }
        void onUpdate(float) override { call(s_functions.onUpdate); }
        void onCollisionStart(const engine::Collision& hit) override { call(s_functions.onCollisionStart, hit); }
        void onCollisionEnd(Entity other) override { call(s_functions.onCollisionEnd, other); }
        void onTriggerEnter(Entity other) override { call(s_functions.onTriggerEnter, other); }
        void onTriggerLeave(Entity other) override { call(s_functions.onTriggerLeave, other); }

        static inline Functions s_functions;

    private:
        template<typename Called, typename... Values>
        void call(const Called& function, const Values&... values)
        {
            if(function)
                function(*this, values...);
        }
    };

    class PlayedScene
    {
    public:
        static constexpr float k_frame = 1.0f / 144.0f;
        static constexpr RigidBody k_floating{.mass = 2.0f, .gravityScale = 0.0f, .linearDamping = 0.0f, .angularDamping = 0.0f};

        PlayedScene()
        {
            m_scripts.add<Actor>("Actor");
            Actor::s_functions = {};
        }

        ~PlayedScene()
        {
            Actor::s_functions = {};
        }

        static Entity addBox(Scene& scene, const math::Vec3& position, const RigidBody& body = k_floating, const math::Vec3& size = math::Vec3(1.0f))
        {
            Entity box = addWall(scene, position, size);
            box.add<RigidBody>(body);
            return box;
        }

        static Entity addWall(Scene& scene, const math::Vec3& position, const math::Vec3& size = math::Vec3(1.0f))
        {
            Entity wall = scene.createEntity();
            wall.transform().position = position;
            wall.add<BoxCollider>({.size = size});
            return wall;
        }

        static Entity addArea(Scene& scene, const math::Vec3& position, const math::Vec3& size = math::Vec3(1.0f))
        {
            Entity area = addWall(scene, position, size);
            area.get<BoxCollider>()->trigger = true;
            return area;
        }

        static void addActor(Entity entity)
        {
            entity.add<Scripts>({{"Actor"}});
        }

        void start(Entity actor, Actor::Functions functions)
        {
            addActor(actor);
            start(std::move(functions));
        }

        void start(Actor::Functions functions)
        {
            Actor::s_functions = std::move(functions);
            m_simulation.start(scene, m_scripts, m_inputMap);
        }

        void stop()
        {
            m_simulation.stop();
        }

        void runFrame()
        {
            m_simulation.update(k_frame, m_input.get());
        }

        void run(float seconds)
        {
            for(int i = 0; i < int(std::round(seconds / k_frame)); ++i)
                runFrame();
        }

        Scene scene{"Test"};

    private:
        engine::script::ScriptRegistry m_scripts;
        engine::InputMap m_inputMap;
        platform::TestInput m_input;
        engine::Simulation m_simulation;
    };

    inline bool isNear(const math::Vec3& first, const math::Vec3& second, float distance = 0.05f)
    {
        return math::length(first - second) < distance;
    }
} //namespace vlx::tests

#endif //VLX_TESTS_PLAYED_SCENE_HPP

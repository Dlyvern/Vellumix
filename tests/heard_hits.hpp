#ifndef VLX_TESTS_HEARD_HITS_HPP
#define VLX_TESTS_HEARD_HITS_HPP

#include "played_scene.hpp"

#include "engine/collision.hpp"

#include <algorithm>
#include <vector>

namespace vlx::tests
{
    using engine::Collision;

    class HeardHits
    {
    public:
        enum class Kind
        {
            CollisionStart,
            CollisionEnd,
            TriggerEnter,
            TriggerLeave
        };

        struct News
        {
            Kind kind{Kind::CollisionStart};
            Entity listener;
            Entity other;
            Collision hit;
        };

        Actor::Functions listen(Actor::Functions functions = {})
        {
            functions.onCollisionStart = [this](Actor& actor, const Collision& hit) { m_news.push_back({Kind::CollisionStart, actor.entity(), hit.entity, hit}); };
            functions.onCollisionEnd = [this](Actor& actor, Entity other) { m_news.push_back({Kind::CollisionEnd, actor.entity(), other, {}}); };
            functions.onTriggerEnter = [this](Actor& actor, Entity other) { m_news.push_back({Kind::TriggerEnter, actor.entity(), other, {}}); };
            functions.onTriggerLeave = [this](Actor& actor, Entity other) { m_news.push_back({Kind::TriggerLeave, actor.entity(), other, {}}); };
            return functions;
        }

        int count(Kind kind, const Entity& listener, const Entity& other) const
        {
            return int(std::ranges::count_if(m_news, [&](const News& news) { return news.kind == kind && news.listener == listener && news.other == other; }));
        }

        int countAll() const
        {
            return int(m_news.size());
        }

        Collision getHit(const Entity& listener) const
        {
            const auto found = std::ranges::find(m_news, listener, &News::listener);
            return found == m_news.end() ? Collision() : found->hit;
        }

        Collision getHit(const Entity& listener, const Entity& other) const
        {
            const auto found = std::ranges::find_if(m_news, [&](const News& news) { return news.kind == Kind::CollisionStart && news.listener == listener && news.other == other; });
            return found == m_news.end() ? Collision() : found->hit;
        }

        void forget()
        {
            m_news.clear();
        }

    private:
        std::vector<News> m_news;
    };
} //namespace vlx::tests

#endif //VLX_TESTS_HEARD_HITS_HPP

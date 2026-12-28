#include "engine/events/events.hpp"

#include <doctest/doctest.h>

#include <memory>
#include <string>

namespace vlx::tests
{
    using engine::Connection;
    using engine::Events;

    TEST_CASE("Events: they arrive in the order sent, one sent by a listener comes next time")
    {
        struct Step { int number{0}; };
        struct Shot { int number{0}; };

        Events events;
        std::string log;

        const Connection steps = events.on<Step>([&](const Step& step)
        {
            log += "step " + std::to_string(step.number) + ", ";

            if(step.number == 1)
                events.send(Shot{6});
        });

        const Connection shots = events.on<Shot>([&](const Shot& shot)
        {
            log += "shot " + std::to_string(shot.number) + ", ";
        });

        events.send(Step{1});
        events.send(Shot{2});
        events.send(Step{3});
        events.send(Step{4});
        events.send(Shot{5});
        CHECK(log == "");

        events.deliver();
        CHECK(log == "step 1, shot 2, step 3, step 4, shot 5, ");

        log.clear();
        events.deliver();
        CHECK(log == "shot 6, ");

        log.clear();
        events.deliver();
        CHECK(log == "");
    }

    TEST_CASE("Events: listeners can disconnect while events are delivered and outlive Events")
    {
        struct Step {};

        int calls = 0;

        SUBCASE("A listener disconnects itself")
        {
            Events events;
            Connection connection;
            connection = events.on<Step>([&](const Step&)
            {
                ++calls;
                connection.disconnect();
            });

            events.send(Step{});
            events.send(Step{});
            events.deliver();
            events.send(Step{});
            events.deliver();

            CHECK(calls == 1);
            CHECK_FALSE(connection.isConnected());
        }

        SUBCASE("A listener disconnects the next one")
        {
            Events events;
            Connection second;
            const Connection first = events.on<Step>([&](const Step&) { second.disconnect(); });
            second = events.on<Step>([&](const Step&) { ++calls; });

            events.send(Step{});
            events.deliver();

            CHECK(calls == 0);
            CHECK(first.isConnected());
        }

        SUBCASE("A destroyed connection hears nothing")
        {
            Events events;

            {
                const Connection connection = events.on<Step>([&](const Step&) { ++calls; });
                events.send(Step{});
            }

            events.deliver();
            CHECK(calls == 0);
        }

        SUBCASE("A connection outlives Events")
        {
            auto events = std::make_unique<Events>();
            Connection connection = events->on<Step>([&](const Step&) { ++calls; });
            CHECK(connection.isConnected());

            events.reset();
            CHECK_FALSE(connection.isConnected());

            connection.disconnect();
            CHECK(calls == 0);
        }
    }
} //namespace vlx::tests

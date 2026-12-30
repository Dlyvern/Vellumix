#include "tools/log_history.hpp"

#include "vellumix/core/log.hpp"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>

namespace vlx::tests
{
    using editor::tools::LogHistory;

    TEST_CASE("Log: only messages after an earlier answer come back")
    {
        const LogHistory log;
        CHECK(log.read({}).messages.empty());
        CHECK(log.read({}).next == 1);

        VLX_INFO("Log test: first");
        VLX_WARN("Log test: second");

        const LogHistory::Result all = log.read({});
        REQUIRE(all.messages.size() == 2);
        CHECK(all.messages[0].text == "Log test: first");
        CHECK(all.messages[0].level == core::LogLevel::Info);
        CHECK(all.messages[1].text == "Log test: second");
        CHECK(all.messages[1].level == core::LogLevel::Warn);
        CHECK(all.warnings == 1);
        CHECK(all.errors == 0);

        CHECK(log.read({.since = all.next}).messages.empty());
        CHECK(log.read({.since = all.next}).warnings == 0);

        VLX_ERROR("Log test: third");

        const LogHistory::Result newer = log.read({.since = all.next});
        REQUIRE(newer.messages.size() == 1);
        CHECK(newer.messages[0].text == "Log test: third");
        CHECK(newer.messages[0].number == all.next);
        CHECK(newer.warnings == 0);
        CHECK(newer.errors == 1);
        CHECK(newer.next == all.next + 1);
    }

    TEST_CASE("Log: level, text and limit leave messages out, but every warning and error counts")
    {
        const LogHistory log;

        VLX_INFO("Log test: [vulkan] info");
        VLX_WARN("Log test: [vulkan] warning");
        VLX_ERROR("Log test: other error");
        VLX_ERROR("Log test: [vulkan] error");

        const LogHistory::Result warnings = log.read({.lowestLevel = core::LogLevel::Warn});
        CHECK(warnings.messages.size() == 3);
        CHECK(warnings.leftOut == 0);

        const LogHistory::Result vulkan = log.read({.lowestLevel = core::LogLevel::Error, .text = "[VULKAN]"});
        REQUIRE(vulkan.messages.size() == 1);
        CHECK(vulkan.messages[0].text == "Log test: [vulkan] error");
        CHECK(vulkan.warnings == 1);
        CHECK(vulkan.errors == 2);

        const LogHistory::Result newest = log.read({.limit = 2});
        REQUIRE(newest.messages.size() == 2);
        CHECK(newest.messages[0].text == "Log test: other error");
        CHECK(newest.messages[1].text == "Log test: [vulkan] error");
        CHECK(newest.leftOut == 2);

        const LogHistory::Result counts = log.read({.limit = 0});
        CHECK(counts.messages.empty());
        CHECK(counts.leftOut == 4);
        CHECK(counts.warnings == 1);
        CHECK(counts.errors == 2);
    }

    TEST_CASE("Log: the oldest messages are forgotten, and the answer says how many")
    {
        const LogHistory log;
        constexpr uint32_t k_extra = 3;

        for(size_t i = 0; i < LogHistory::k_keptMessages + k_extra; ++i)
            VLX_INFO("Log test: message {}", i);

        const LogHistory::Result all = log.read({.limit = LogHistory::k_keptMessages});
        REQUIRE(all.messages.size() == LogHistory::k_keptMessages);
        CHECK(all.forgotten == k_extra);
        CHECK(all.messages.front().text == "Log test: message 3");
        CHECK(all.messages.front().number == k_extra + 1);

        CHECK(log.read({.since = 2}).forgotten == k_extra - 1);
        CHECK(log.read({.since = k_extra + 1}).forgotten == 0);
        CHECK(log.read({.since = all.next}).messages.empty());
    }
} //namespace vlx::tests

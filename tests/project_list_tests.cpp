#include "project_list.hpp"
#include "test_folder.hpp"

#include "vellumix/project/project.hpp"

#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <string>

namespace vlx::tests
{
    TEST_CASE("Project list: an open list keeps projects that another program adds")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "projects.json";

        const auto makeProject = [&folder](const std::string& name)
        {
            project::Project project;
            project.name = name;
            project.file = folder.getPath() / (name + ".vlxproject");
            return project;
        };

        folio::ProjectList open(file);
        REQUIRE(open.load());
        REQUIRE(open.add(makeProject("First")));
        CHECK_FALSE(open.reloadIfChanged());

        folio::ProjectList other(file);
        REQUIRE(other.load());
        REQUIRE(other.add(makeProject("Second")));
        std::filesystem::last_write_time(file, std::filesystem::last_write_time(file) + std::chrono::seconds(1));

        REQUIRE(open.add(makeProject("Third")));
        CHECK(open.getEntries().size() == 3);
        CHECK_FALSE(open.reloadIfChanged());

        REQUIRE(other.load());
        CHECK(other.getEntries().size() == 3);

        REQUIRE(other.add(makeProject("Third")));
        CHECK(other.getEntries().size() == 3);
    }
} //namespace vlx::tests

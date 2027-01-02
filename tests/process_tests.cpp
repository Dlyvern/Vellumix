#include "test_folder.hpp"
#include "wait_for.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/platform/child_process.hpp"
#include "vellumix/platform/process.hpp"

#include <doctest/doctest.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace vlx::tests
{
    TEST_CASE("Process: a program gets its start arguments unchanged, also with foreign letters")
    {
        const TestFolder folder;

        const std::vector<std::string> arguments
        {
            "--print-arguments",
            core::toUtf8(u8"\u00FC \u041F \u65E5 \U0001F600"),
            "C:\\folder with spaces\\",
            "a \"quoted\" word",
            "",
            "last"
        };

        platform::ChildProcessDesc desc;
        desc.executable = platform::getExecutablePath();
        desc.arguments = arguments;
        desc.workingDirectory = folder.getPath();
        desc.logFile = folder.getPath() / "arguments.txt";

        const auto process = platform::ChildProcess::start(desc);
        REQUIRE(process != nullptr);
        REQUIRE(waitFor([&process] { return !process->isRunning(); }));
        CHECK(process->getExitCode() == 0);

        std::ifstream file(desc.logFile);
        std::vector<std::string> received;

        for(std::string line; std::getline(file, line);)
            received.push_back(line);

        REQUIRE(received.size() == arguments.size());

        for(size_t i = 0; i < arguments.size(); ++i)
            CHECK(received[i] == arguments[i]);
    }

    TEST_CASE("Process: a program without a log file starts and leaves no file")
    {
        const TestFolder folder;

        platform::ChildProcessDesc desc;
        desc.executable = platform::getExecutablePath();
        desc.arguments = {"--print-arguments"};
        desc.workingDirectory = folder.getPath();

        const auto process = platform::ChildProcess::start(desc);
        REQUIRE(process != nullptr);
        REQUIRE(waitFor([&process] { return !process->isRunning(); }));
        CHECK(process->getExitCode() == 0);
        CHECK(std::filesystem::is_empty(folder.getPath()));
    }
} //namespace vlx::tests

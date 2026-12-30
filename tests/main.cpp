#include "vellumix/core/log.hpp"
#include "vellumix/platform/process.hpp"

#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv)
{
    const std::vector<std::string> arguments = vlx::platform::getArguments(argc, argv);

    if(!arguments.empty() && arguments.front() == "--print-arguments")
    {
        for(const std::string& argument : arguments)
            std::cout << argument << '\n';

        return 0;
    }

    vlx::core::setLogToStderr(false);

    return doctest::Context(argc, argv).run();
}

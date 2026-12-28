#include "vellumix/core/log.hpp"

#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

int main(int argc, char** argv)
{
    vlx::core::setLogToStderr(false);

    return doctest::Context(argc, argv).run();
}

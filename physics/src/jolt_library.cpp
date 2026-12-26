#include "jolt_library.hpp"

#include "vellumix/core/log.hpp"

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/IssueReporting.h>
#include <Jolt/Core/Memory.h>
#include <Jolt/RegisterTypes.h>

#include <array>
#include <cstdarg>
#include <cstdio>

namespace vlx::physics
{
    void JoltLibrary::start()
    {
        static const JoltLibrary library;
    }

    JoltLibrary::JoltLibrary()
    {
        JPH::RegisterDefaultAllocator();
        JPH::Trace = writeMessage;
        JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = reportAssert;)

        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    }

    JoltLibrary::~JoltLibrary()
    {
        JPH::UnregisterTypes();

        delete JPH::Factory::sInstance;
        JPH::Factory::sInstance = nullptr;
    }

    void JoltLibrary::writeMessage(const char* format, ...)
    {
        std::array<char, 1024> text{};

        va_list arguments;
        va_start(arguments, format);
        std::vsnprintf(text.data(), text.size(), format, arguments);
        va_end(arguments);

        VLX_WARN("Jolt: {}", text.data());
    }

    bool JoltLibrary::reportAssert(const char* expression, const char* message, const char* file, JPH::uint line)
    {
        VLX_ERROR("Jolt check failed: {} {} ({}:{})", expression, message ? message : "", file, line);
        return true;
    }
} //namespace vlx::physics

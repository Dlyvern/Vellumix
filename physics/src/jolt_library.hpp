#ifndef VLX_PHYSICS_JOLT_LIBRARY_HPP
#define VLX_PHYSICS_JOLT_LIBRARY_HPP

#include <Jolt/Jolt.h>

namespace vlx::physics
{
    class JoltLibrary
    {
    public:
        static void start();

        ~JoltLibrary();
        JoltLibrary(const JoltLibrary&) = delete;
        JoltLibrary& operator=(const JoltLibrary&) = delete;

    private:
        JoltLibrary();

        static void writeMessage(const char* format, ...);
        static bool reportAssert(const char* expression, const char* message, const char* file, JPH::uint line);
    };
} //namespace vlx::physics

#endif //VLX_PHYSICS_JOLT_LIBRARY_HPP

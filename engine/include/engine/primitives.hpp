#ifndef VLX_ENGINE_PRIMITIVES_HPP
#define VLX_ENGINE_PRIMITIVES_HPP

namespace vlx::engine
{   
    //Static class to create primitives
    class Primitives
    {
    public:
        static void cube(float size = 1);
        static void sphere(float radius = 1);
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PRIMITIVES_HPP
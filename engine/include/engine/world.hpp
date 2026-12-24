#ifndef VLX_ENGINE_WORLD_HPP
#define VLX_ENGINE_WORLD_HPP

#include "scene.hpp"

#include <memory>
#include <string>
#include <vector>

namespace vlx::engine
{
    class World
    {
    public:
        World() = default;
        World(const World&) = delete;
        World& operator=(const World&) = delete;

        Scene& createScene(std::string name);

        Scene& copyScene(const Scene& scene);

        // Destroys the scene and all its entities, Entity handles into it become invalid
        void destroyScene(Scene& scene);

        // fn(Scene&)
        template<typename Fn>
        void forEachScene(Fn&& fn)
        {
            for(auto& scene : m_scenes)
                fn(*scene);
        }

    private:
        std::vector<std::unique_ptr<Scene>> m_scenes; // unique_ptr: Scene addresses stay stable
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_WORLD_HPP

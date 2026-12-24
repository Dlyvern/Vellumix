#include "engine/world.hpp"
#include "engine/scene.hpp"

#include <algorithm>

namespace vlx::engine
{
    Scene& World::createScene(std::string name)
    {
        m_scenes.push_back(std::make_unique<Scene>(std::move(name)));
        return *m_scenes.back();
    }

    Scene& World::copyScene(const Scene& scene)
    {
        m_scenes.push_back(scene.clone());
        return *m_scenes.back();
    }

    void World::destroyScene(Scene& scene)
    {
        std::erase_if(m_scenes, [&scene](const std::unique_ptr<Scene>& owned)
        {
            return owned.get() == &scene;
        });
    }
} //namespace vlx::engine

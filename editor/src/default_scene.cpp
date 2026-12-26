#include "default_scene.hpp"

#include "engine/components/light.hpp"
#include "engine/components/name.hpp"
#include "engine/components/sky.hpp"

namespace vlx::editor
{
    void createDefaultScene(engine::Scene& scene)
    {
        engine::Entity sun = scene.createEntity();
        sun.add<engine::components::Name>(engine::components::Name{"Sun"});
        sun.transform().position = {0.0f, 3.0f, 0.0f};
        sun.transform().rotation = math::angleAxis(math::radians(50.0f), {0.0f, 1.0f, 0.0f}) * math::angleAxis(math::radians(-60.0f), {1.0f, 0.0f, 0.0f});
        sun.add<engine::components::DirectionalLight>();

        engine::Entity sky = scene.createEntity();
        sky.add<engine::components::Name>(engine::components::Name{"Sky"});
        sky.add<engine::components::Sky>();
    }
} //namespace vlx::editor

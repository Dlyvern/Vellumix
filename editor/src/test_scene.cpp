#include "test_scene.hpp"

#include "engine/assets/texture_data.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/primitives.hpp"
#include "engine/upload.hpp"

#include <array>

namespace vlx::editor
{
    TestScene createTestScene(gpu::Device& device, engine::AssetStore& assets, engine::Scene& scene, const std::filesystem::path& texturePath)
    {
        engine::Material material;
        material.name = "Cube";

        if(!texturePath.empty())
        {
            engine::assets::TextureData data;

            if(engine::assets::loadTexture(texturePath, data))
            {
                if(auto texture = engine::uploadTexture(device, data, true))
                    material.baseColor = assets.add(std::move(texture));
            }
        }

        const std::array<engine::MaterialId, 1> materials{assets.add(std::move(material))};

        engine::Mesh mesh;

        if(!engine::uploadMesh(device, engine::Primitives::cube(), materials, mesh))
            return {};

        const engine::MeshId cubeMesh = assets.add(std::move(mesh));

        TestScene testScene;
        testScene.spinningCube = scene.createEntity();
        testScene.spinningCube.add<engine::components::StaticMesh>(engine::components::StaticMesh{cubeMesh});

        engine::Entity smallCube = scene.createEntity();
        smallCube.transform().position = {1.5f, 0.0f, -1.0f};
        smallCube.transform().scale = math::Vec3(0.5f);
        smallCube.add<engine::components::StaticMesh>(engine::components::StaticMesh{cubeMesh});

        return testScene;
    }
} //namespace vlx::editor

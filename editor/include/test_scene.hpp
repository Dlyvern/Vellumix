#ifndef VLX_EDITOR_TEST_SCENE_HPP
#define VLX_EDITOR_TEST_SCENE_HPP

#include "engine/asset_store.hpp"
#include "engine/scene.hpp"

#include "vellumix/gpu/device.hpp"

#include <filesystem>

namespace vlx::editor
{
    struct TestScene
    {
        engine::Entity spinningCube;
    };

    TestScene createTestScene(gpu::Device& device, engine::AssetStore& assets, engine::Scene& scene, const std::filesystem::path& texturePath);
} //namespace vlx::editor

#endif //VLX_EDITOR_TEST_SCENE_HPP

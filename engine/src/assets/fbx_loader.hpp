#ifndef VLX_ENGINE_ASSETS_FBX_LOADER_HPP
#define VLX_ENGINE_ASSETS_FBX_LOADER_HPP

#include "engine/assets/model_data.hpp"

#include <filesystem>
#include <functional>

namespace vlx::engine::assets
{
    bool loadFbx(const std::filesystem::path& path, ModelData& out, const std::function<void(float)>& onProgress = {});
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_FBX_LOADER_HPP

#ifndef VLX_ENGINE_ASSETS_IMPORTED_TEXTURE_HPP
#define VLX_ENGINE_ASSETS_IMPORTED_TEXTURE_HPP

#include "assets/texture_cache.hpp"
#include "assets/texture_source.hpp"

#include "engine/assets/texture_data.hpp"
#include "engine/assets/texture_import.hpp"

#include <optional>

namespace vlx::engine::assets
{
    struct ImportedTexture
    {
        TextureData data;
        bool cached{false};

        static std::optional<ImportedTexture> load(const TextureCache& cache, const TextureSource& source, const TextureImport& settings, bool saves);
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_IMPORTED_TEXTURE_HPP

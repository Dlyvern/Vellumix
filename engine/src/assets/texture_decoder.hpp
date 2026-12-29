#ifndef VLX_ENGINE_ASSETS_TEXTURE_DECODER_HPP
#define VLX_ENGINE_ASSETS_TEXTURE_DECODER_HPP

#include "engine/assets/texture_data.hpp"

#include <cstddef>

namespace vlx::engine::assets
{
    TextureData decodeLevel(TextureData texture, size_t level);
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_TEXTURE_DECODER_HPP

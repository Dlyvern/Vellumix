#ifndef VLX_EDITOR_TEXTURE_CONTENT_HPP
#define VLX_EDITOR_TEXTURE_CONTENT_HPP

#include "engine/assets/shader_graph.hpp"

#include <filesystem>

namespace vlx::editor
{
    engine::assets::TextureContent guessTextureContent(const std::filesystem::path& texture);
} //namespace vlx::editor

#endif //VLX_EDITOR_TEXTURE_CONTENT_HPP

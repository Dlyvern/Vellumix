#ifndef VLX_ENGINE_PACK_PACK_PROGRAM_HPP
#define VLX_ENGINE_PACK_PACK_PROGRAM_HPP

#include "engine/scene_programs.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace vlx::engine
{
    std::vector<std::byte> writePackProgram(const SceneProgram& program);
    std::optional<SceneProgram> readPackProgram(std::span<const std::byte> bytes);
} //namespace vlx::engine

#endif //VLX_ENGINE_PACK_PACK_PROGRAM_HPP

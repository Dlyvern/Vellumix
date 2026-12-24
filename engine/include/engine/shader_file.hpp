#ifndef VLX_ENGINE_SHADER_FILE_HPP
#define VLX_ENGINE_SHADER_FILE_HPP

#include <cstdint>
#include <filesystem>
#include <vector>

namespace vlx::engine
{
    std::vector<uint32_t> loadSpirv(const std::filesystem::path& path);
} //namespace vlx::engine

#endif //VLX_ENGINE_SHADER_FILE_HPP

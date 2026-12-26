#ifndef VLX_GPU_SHADER_FILE_HPP
#define VLX_GPU_SHADER_FILE_HPP

#include <cstdint>
#include <filesystem>
#include <vector>

namespace vlx::gpu
{
    std::vector<uint32_t> loadSpirv(const std::filesystem::path& path);
} //namespace vlx::gpu

#endif //VLX_GPU_SHADER_FILE_HPP

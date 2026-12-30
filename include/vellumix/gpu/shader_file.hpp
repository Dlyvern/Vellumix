#ifndef VLX_GPU_SHADER_FILE_HPP
#define VLX_GPU_SHADER_FILE_HPP

#include "shader.hpp"

#include <string_view>

namespace vlx::gpu
{
    Shader loadShader(std::string_view name);
} //namespace vlx::gpu

#endif //VLX_GPU_SHADER_FILE_HPP

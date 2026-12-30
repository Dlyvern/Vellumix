#include "vellumix/gpu/shader_file.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/platform/process.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <utility>
#include <vector>

namespace vlx::gpu
{
    Shader loadShader(std::string_view name)
    {
        std::filesystem::path path = platform::getExecutableDirectory() / "shaders" / name;
        path += ".spv";

        std::ifstream file(path, std::ios::binary | std::ios::ate);

        if(!file)
        {
            VLX_ERROR("Failed to open shader: {}", core::toUtf8(path));
            return {};
        }

        const auto size = static_cast<size_t>(file.tellg());

        std::vector<uint32_t> code(size / sizeof(uint32_t));

        file.seekg(0);
        file.read(reinterpret_cast<char*>(code.data()), code.size() * sizeof(uint32_t));

        return Shader(std::move(code));
    }
} //namespace vlx::gpu

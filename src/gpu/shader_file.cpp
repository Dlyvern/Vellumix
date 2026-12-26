#include "vellumix/gpu/shader_file.hpp"

#include "vellumix/core/log.hpp"

#include <fstream>

namespace vlx::gpu
{
    std::vector<uint32_t> loadSpirv(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary | std::ios::ate);

        if(!file)
        {
            VLX_ERROR("Failed to open shader: {}", path.string());
            return {};
        }

        const auto size = static_cast<size_t>(file.tellg());

        std::vector<uint32_t> code(size / sizeof(uint32_t));

        file.seekg(0);
        file.read(reinterpret_cast<char*>(code.data()), code.size() * sizeof(uint32_t));

        return code;
    }
} //namespace vlx::gpu

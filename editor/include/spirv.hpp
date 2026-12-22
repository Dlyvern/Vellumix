#ifndef VLX_EDITOR_SPIRV_HPP
#define VLX_EDITOR_SPIRV_HPP

#include <cstdint>
#include <filesystem>
#include <vector>

namespace vlx::editor
{
    std::vector<uint32_t> loadSpirv(const std::filesystem::path& path);

} //namespace vlx::editor

#endif //VLX_EDITOR_SPIRV_HPP

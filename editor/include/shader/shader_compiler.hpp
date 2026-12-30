#ifndef VLX_EDITOR_SHADER_COMPILER_HPP
#define VLX_EDITOR_SHADER_COMPILER_HPP

#include "engine/assets/shader_cache.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor
{
    struct CompiledShader
    {
        std::vector<uint32_t> code;
        std::string error;
        std::string log;
        std::optional<uint32_t> materialLine;
        bool cached{false};
    };

    class ShaderCompiler
    {
    public:
        explicit ShaderCompiler(std::filesystem::path sources);
        ~ShaderCompiler();
        ShaderCompiler(const ShaderCompiler&) = delete;
        ShaderCompiler& operator=(const ShaderCompiler&) = delete;

        CompiledShader load(const engine::assets::ShaderCache& cache, std::string_view setup, std::string_view shader, std::string_view material) const;
        CompiledShader compile(std::string_view shader, std::string_view material) const;
        uint64_t readContent(std::string_view shader, std::string_view material) const;

    private:
        class Includer;

        std::optional<std::string> readSource(std::string_view name) const;
        static void findError(const std::string& log, CompiledShader& out);

        std::filesystem::path m_sources;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SHADER_COMPILER_HPP

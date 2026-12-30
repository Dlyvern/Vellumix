#ifndef VLX_EDITOR_MATERIAL_SHADER_HPP
#define VLX_EDITOR_MATERIAL_SHADER_HPP

#include "shader/material_compiler.hpp"

#include "engine/assets/material_file.hpp"
#include "engine/assets/shader_graph.hpp"
#include "engine/material_program.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace vlx::editor
{
    class MaterialShader
    {
    public:
        enum class State
        {
            Compiled,
            Changed,
            Compiling,
            Failed
        };

        explicit MaterialShader(MaterialCompiler& compiler);
        MaterialShader(const MaterialShader&) = delete;
        MaterialShader& operator=(const MaterialShader&) = delete;

        void reset();
        void compile(const engine::assets::ShaderGraph& graph, const std::filesystem::path& cacheDirectory);
        bool update();

        State getState(const engine::assets::ShaderGraph& graph) const;
        std::string getError() const;
        std::optional<uint32_t> getErrorNode() const;

        engine::assets::MaterialFile makeShown(const engine::assets::MaterialFile& material) const;
        const std::shared_ptr<const engine::MaterialProgram>& getProgram() const;

    private:
        static engine::assets::ShaderGraph takeValues(engine::assets::ShaderGraph compiled, const engine::assets::ShaderGraph& current);

        MaterialCompiler& m_compiler;
        std::shared_ptr<const MaterialCompiler::Job> m_job;
        engine::assets::ShaderGraph m_requested;
        engine::assets::ShaderGraph m_compiled;
        std::shared_ptr<const engine::MaterialProgram> m_program;
        bool m_hasFailed{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MATERIAL_SHADER_HPP

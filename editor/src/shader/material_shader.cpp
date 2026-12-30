#include "shader/material_shader.hpp"

#include "engine/assets/shader_plan.hpp"

#include <utility>

namespace vlx::editor
{
    using engine::assets::MaterialFile;
    using engine::assets::ShaderGraph;
    using engine::assets::ShaderNode;
    using engine::assets::ShaderPlan;
    using engine::assets::TextureContent;

    MaterialShader::MaterialShader(MaterialCompiler& compiler) : m_compiler(compiler)
    {

    }

    void MaterialShader::reset()
    {
        m_job.reset();
        m_program.reset();
        m_hasFailed = false;
    }

    void MaterialShader::compile(const ShaderGraph& graph, const std::filesystem::path& cacheDirectory)
    {
        m_requested = graph;
        m_job = m_compiler.compile(graph, cacheDirectory);
        m_hasFailed = false;
    }

    bool MaterialShader::update()
    {
        if(!m_job || !m_job->getResult() || m_hasFailed)
            return false;

        if(!m_job->getResult()->program)
        {
            m_hasFailed = true;
            return true;
        }

        m_program = m_job->getResult()->program;
        m_compiled = m_requested;
        m_job.reset();
        return true;
    }

    MaterialShader::State MaterialShader::getState(const ShaderGraph& graph) const
    {
        const std::string setup = ShaderPlan(graph).getSetup();

        if(m_job && m_job->getPlan().getSetup() == setup)
            return m_job->getResult() ? State::Failed : State::Compiling;

        return m_program && m_program->setup == setup ? State::Compiled : State::Changed;
    }

    std::string MaterialShader::getError() const
    {
        return m_job && m_job->getResult() ? m_job->getResult()->error : std::string();
    }

    std::optional<uint32_t> MaterialShader::getErrorNode() const
    {
        const std::optional<uint32_t> step = m_job && m_job->getResult() ? m_job->getResult()->errorStep : std::nullopt;
        return step ? std::optional(ShaderPlan(m_requested).getSteps()[*step].node) : std::nullopt;
    }

    MaterialFile MaterialShader::makeShown(const MaterialFile& material) const
    {
        MaterialFile shown = material;

        if(!shown.shader)
            return shown;

        if(!m_program)
            shown.shader.reset();
        else if(ShaderPlan(*shown.shader).getSetup() != m_program->setup)
            shown.shader = takeValues(m_compiled, *material.shader);

        return shown;
    }

    const std::shared_ptr<const engine::MaterialProgram>& MaterialShader::getProgram() const
    {
        return m_program;
    }

    ShaderGraph MaterialShader::takeValues(ShaderGraph compiled, const ShaderGraph& current)
    {
        for(const ShaderNode& node : current.getNodes())
        {
            ShaderNode* shown = compiled.find(node.id);
            const bool isNormal = node.content == TextureContent::Normal;

            if(shown && shown->type == node.type && isNormal == (shown->content == TextureContent::Normal))
                *shown = node;
        }

        return compiled;
    }
} //namespace vlx::editor

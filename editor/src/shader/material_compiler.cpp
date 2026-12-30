#include "shader/material_compiler.hpp"

#include "shader/shader_writer.hpp"

#include "vellumix/core/log.hpp"

#include <chrono>
#include <string_view>
#include <utility>

namespace vlx::editor
{
    using engine::assets::ShaderCache;
    using engine::assets::ShaderPlan;

    MaterialCompiler::Job::Job(ShaderPlan plan) : m_plan(std::move(plan))
    {

    }

    const ShaderPlan& MaterialCompiler::Job::getPlan() const
    {
        return m_plan;
    }

    const std::optional<CompiledMaterial>& MaterialCompiler::Job::getResult() const
    {
        return m_result;
    }

    MaterialCompiler::MaterialCompiler(core::ThreadPool& threadPool, const std::filesystem::path& sources) : m_threadPool(threadPool), m_compiler(std::make_shared<const ShaderCompiler>(sources))
    {

    }

    std::shared_ptr<const MaterialCompiler::Job> MaterialCompiler::compile(const engine::assets::ShaderGraph& graph, const std::filesystem::path& cacheDirectory)
    {
        ShaderPlan plan(graph);

        if(m_running && m_running->job->m_plan.getSetup() == plan.getSetup())
            return m_running->job;

        for(const std::shared_ptr<Job>& job : m_waiting)
        {
            if(job->m_plan.getSetup() == plan.getSetup())
                return job;
        }

        const std::shared_ptr<Job>& job = m_waiting.emplace_back(std::make_shared<Job>(std::move(plan)));
        job->m_cache = cacheDirectory;
        return job;
    }

    void MaterialCompiler::update()
    {
        if(m_running && m_running->result.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            CompiledMaterial result = m_running->result.get();

            if(!result.program)
                VLX_ERROR("A material shader could not be compiled:\n{}", result.log);

            m_running->job->m_result = std::move(result);
            m_running.reset();
        }

        std::erase_if(m_waiting, [](const std::shared_ptr<Job>& job) { return job.use_count() == 1; });

        if(m_running || m_waiting.empty())
            return;

        std::shared_ptr<Job> job = std::move(m_waiting.back());
        m_waiting.pop_back();

        const auto compile = [compiler = m_compiler, cache = ShaderCache(job->m_cache), plan = job->m_plan] { return compileNow(*compiler, cache, plan); };
        m_running = Running{std::move(job), m_threadPool.submit(compile)};
    }

    CompiledMaterial MaterialCompiler::compileNow(const ShaderCompiler& compiler, const ShaderCache& cache, const ShaderPlan& plan)
    {
        constexpr std::string_view k_preview = "preview_material.frag";

        const ShaderWriter writer(plan);
        CompiledShader shader = compiler.load(cache, plan.getSetup(), k_preview, writer.getText());
        CompiledMaterial result{.cached = shader.cached};

        if(shader.code.empty())
        {
            result.error = std::move(shader.error);
            result.log = std::move(shader.log);
            result.errorStep = shader.materialLine ? writer.findStep(*shader.materialLine) : std::nullopt;
            return result;
        }

        result.program = std::make_shared<const engine::MaterialProgram>(engine::MaterialProgram{plan.getSetup(), plan.getValueNodes().size(), gpu::Shader(std::move(shader.code))});
        return result;
    }
} //namespace vlx::editor

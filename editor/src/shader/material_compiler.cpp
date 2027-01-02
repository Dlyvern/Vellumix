#include "shader/material_compiler.hpp"

#include "shader/shader_writer.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <string_view>
#include <utility>

namespace vlx::editor
{
    using engine::MaterialProgram;
    using engine::assets::ShaderCache;
    using engine::assets::ShaderPlan;
    using engine::assets::SurfaceInput;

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

        auto job = std::make_shared<Job>(std::move(plan));

        const auto known = std::ranges::find_if(m_programs, [&job](const auto& program) { return program->setup == job->m_plan.getSetup(); });

        if(known != m_programs.end())
        {
            job->m_result = CompiledMaterial{.program = *known, .cached = true};
            return job;
        }

        job->m_cache = cacheDirectory;
        return m_waiting.emplace_back(std::move(job));
    }

    void MaterialCompiler::update()
    {
        finishRunning();
        forgetUnused();
        std::erase_if(m_waiting, [](const std::shared_ptr<Job>& job) { return job.use_count() == 1; });

        if(m_running || m_waiting.empty())
            return;

        std::shared_ptr<Job> job = std::move(m_waiting.back());
        m_waiting.pop_back();

        const auto compile = [compiler = m_compiler, cache = ShaderCache(job->m_cache), plan = job->m_plan] { return compileNow(*compiler, cache, plan); };
        m_running = Running{std::move(job), m_threadPool.submit(compile)};
    }

    void MaterialCompiler::finishRunning()
    {
        if(!m_running || m_running->result.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;

        CompiledMaterial result = m_running->result.get();

        if(result.program)
            m_programs.push_back(result.program);
        else
            VLX_ERROR("A material shader could not be compiled:\n{}", result.log);

        m_running->job->m_result = std::move(result);
        m_running.reset();
    }

    void MaterialCompiler::forgetUnused()
    {
        std::vector<std::shared_ptr<const MaterialProgram>> unused;

        for(std::shared_ptr<const MaterialProgram>& program : m_programs)
        {
            if(program.use_count() == 1)
                unused.push_back(std::move(program));
        }

        std::erase(m_programs, nullptr);

        for(const std::shared_ptr<const MaterialProgram>& program : unused)
        {
            for(const gpu::Shader& shader : {program->preview, program->cutOut})
            {
                if(onUnused && !shader.empty() && !isUsed(shader))
                    onUnused(shader);
            }
        }
    }

    bool MaterialCompiler::isUsed(const gpu::Shader& shader) const
    {
        return std::ranges::any_of(m_programs, [&shader](const auto& program) { return program->preview == shader || program->cutOut == shader; });
    }

    CompiledMaterial MaterialCompiler::compileNow(const ShaderCompiler& compiler, const ShaderCache& cache, const ShaderPlan& plan)
    {
        struct Pass
        {
            std::string_view file;
            gpu::Shader MaterialProgram::* shader;
            bool isNeeded{true};
        };

        const std::array passes
        {
            Pass{"preview_material.frag", &MaterialProgram::preview},
            Pass{"preview_cutout.frag", &MaterialProgram::cutOut, plan.isJoined(SurfaceInput::CutOut)}
        };

        const ShaderWriter writer(plan);
        MaterialProgram program{.setup = plan.getSetup(), .valueCount = plan.getValues().size(), .moves = plan.usesTime()};
        CompiledMaterial result{.cached = true};

        for(const Pass& pass : passes)
        {
            if(!pass.isNeeded)
                continue;

            CompiledShader shader = compiler.load(cache, plan.getSetup(), pass.file, writer.getText());
            result.cached &= shader.cached;

            if(shader.code.empty())
            {
                result.error = std::move(shader.error);
                result.log = std::move(shader.log);
                result.errorStep = shader.materialLine ? writer.findStep(*shader.materialLine) : std::nullopt;
                return result;
            }

            program.*pass.shader = gpu::Shader(std::move(shader.code));
        }

        result.program = std::make_shared<const MaterialProgram>(std::move(program));
        return result;
    }
} //namespace vlx::editor

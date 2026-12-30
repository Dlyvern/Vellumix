#include "shader/scene_shaders.hpp"

#include "shader/shader_writer.hpp"

#include "engine/assets/material_file.hpp"
#include "engine/assets/shader_plan.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <string_view>
#include <system_error>
#include <utility>

namespace vlx::editor
{
    using engine::ProgramId;
    using engine::SceneProgram;
    using engine::assets::AlphaMode;
    using engine::assets::ShaderCache;
    using engine::assets::ShaderPlan;
    using engine::assets::SurfaceInput;

    struct ScenePass
    {
        std::string_view file;
        gpu::Shader SceneProgram::* shader;
        bool isTranslucent{false};
    };

    static constexpr std::array k_passes
    {
        ScenePass{"static_mesh.frag", &SceneProgram::lit},
        ScenePass{"static_mesh_surface.frag", &SceneProgram::surface},
        ScenePass{"static_mesh_subsurface.frag", &SceneProgram::surfaceWithSubsurface},
        ScenePass{"probe_look.frag", &SceneProgram::probeLook},
        ScenePass{"static_mesh_translucent.frag", &SceneProgram::translucent, true},
        ScenePass{"static_mesh.frag", &SceneProgram::translucentAsSolid, true},
        ScenePass{"translucent_motion.frag", &SceneProgram::translucentMotion, true},
        ScenePass{"background_scatter.frag", &SceneProgram::backgroundScatter, true}
    };

    SceneShaders::SceneShaders(core::ThreadPool& threadPool, const std::filesystem::path& sources, const engine::assets::AssetDatabase& database, engine::ScenePrograms& programs)
        : m_threadPool(threadPool), m_database(database), m_programs(programs), m_compiler(std::make_shared<const ShaderCompiler>(sources))
    {

    }

    void SceneShaders::setUsed(const UsedShaders& used)
    {
        const auto isWanted = [&](const std::string& setup) { return used.contains(setup) || isSaved(setup); };

        std::erase_if(m_waiting, [&isWanted](const Job& job) { return !isWanted(job.setup); });

        for(const ProgramId id : m_programs.getAll())
        {
            const SceneProgram program = *m_programs.get(id);

            if(isWanted(program.setup))
                continue;

            m_programs.remove(id);

            for(const ScenePass& pass : k_passes)
            {
                if(!(program.*pass.shader).empty())
                    onUnused(program.*pass.shader);
            }
        }

        for(const auto& [setup, source] : used)
        {
            if(m_failed.contains(setup) || m_programs.find(setup).valid())
                continue;

            if(const std::optional<std::filesystem::path> material = m_database.findPath(source))
                request(setup, *material);
        }
    }

    void SceneShaders::showSaved(const std::filesystem::path& material)
    {
        m_saved.erase(material);

        engine::assets::MaterialFile file;

        if(!engine::assets::loadMaterial(material, file) || !file.shader)
        {
            onReady(material);
            return;
        }

        const std::string setup = SceneProgram::makeSetup(ShaderPlan(*file.shader), file.surface);
        m_failed.erase(setup);
        m_saved.emplace(material, Saved{setup, std::move(file)});
        showReady();
    }

    void SceneShaders::update()
    {
        finishJobs();
        showReady();

        for(const auto& [material, saved] : m_saved)
        {
            if(!m_programs.find(saved.setup).valid())
                request(saved.setup, material);
        }

        startJobs();
    }

    bool SceneShaders::isCompiling() const
    {
        return !m_waiting.empty() || !m_running.empty();
    }

    engine::ProgramMaker SceneShaders::getProgramMaker() const
    {
        return [compiler = m_compiler, cache = ShaderCache(m_database.getCacheDirectory())](const std::filesystem::path& material, const std::string& setup)
        {
            Result result = compile(*compiler, cache, material, setup);

            if(!result.error.empty())
                VLX_ERROR("The shader of the material {} could not be made:\n{}", core::toUtf8(material), result.error);

            return std::move(result.program);
        };
    }

    void SceneShaders::finishJobs()
    {
        for(Job& job : m_running)
        {
            if(job.result.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                continue;

            Result result = job.result.get();

            if(result.program)
            {
                m_programs.add(*std::move(result.program));
                continue;
            }

            const bool hasOtherBoxes = result.error.empty();
            std::erase_if(m_saved, [&](const auto& saved) { return saved.second.setup == job.setup && (!hasOtherBoxes || saved.first == job.material); });

            if(hasOtherBoxes)
                continue;

            m_failed.insert(job.setup);
            VLX_ERROR("The shader of the material {} could not be made, objects in the scene keep the look they have:\n{}", core::toUtf8(job.material), result.error);
        }

        std::erase_if(m_running, [](const Job& job) { return !job.result.valid(); });
    }

    void SceneShaders::showReady()
    {
        std::vector<std::filesystem::path> ready;

        for(const auto& [material, saved] : m_saved)
        {
            const ProgramId program = m_programs.find(saved.setup);

            if(program.valid() && (!canShow || canShow(saved.file, program)))
                ready.push_back(material);
        }

        for(const std::filesystem::path& material : ready)
        {
            m_saved.erase(material);
            std::error_code error;

            if(std::filesystem::exists(material, error))
                onReady(material);
            else
                VLX_WARN("The material file {} is gone, objects in the scene keep the look they have", core::toUtf8(material));
        }
    }

    void SceneShaders::startJobs()
    {
        constexpr size_t k_jobsAtOnce = 4;

        while(!m_waiting.empty() && m_running.size() < k_jobsAtOnce)
        {
            Job job = std::move(m_waiting.front());
            m_waiting.pop_front();

            job.result = m_threadPool.submit([compiler = m_compiler, cache = ShaderCache(m_database.getCacheDirectory()), material = job.material, setup = job.setup]
            {
                return compile(*compiler, cache, material, setup);
            });

            m_running.push_back(std::move(job));
        }
    }

    void SceneShaders::request(const std::string& setup, const std::filesystem::path& material)
    {
        const auto makesSetup = [&setup](const Job& job) { return job.setup == setup; };

        if(std::ranges::none_of(m_waiting, makesSetup) && std::ranges::none_of(m_running, makesSetup))
            m_waiting.push_back({setup, material, {}});
    }

    bool SceneShaders::isSaved(const std::string& setup) const
    {
        return std::ranges::any_of(m_saved, [&setup](const auto& saved) { return saved.second.setup == setup; });
    }

    SceneShaders::Result SceneShaders::compile(const ShaderCompiler& compiler, const ShaderCache& cache, const std::filesystem::path& material, const std::string& setup)
    {
        engine::assets::MaterialFile file;

        if(!engine::assets::loadMaterial(material, file) || !file.shader)
            return {};

        const ShaderPlan plan(*file.shader);

        if(SceneProgram::makeSetup(plan, file.surface) != setup)
            return {};

        const ShaderWriter writer(plan);
        const bool isTranslucent = file.surface == AlphaMode::Translucent;

        Result result{.cached = true};
        result.program = SceneProgram{.setup = setup, .valueCount = plan.getValueNodes().size(), .hasSubsurface = file.shader->isJoined(SurfaceInput::Subsurface), .hasRoughness = file.shader->isJoined(SurfaceInput::Roughness)};

        for(const ScenePass& pass : k_passes)
        {
            if(pass.isTranslucent != isTranslucent)
                continue;

            CompiledShader shader = compiler.load(cache, setup, pass.file, writer.getText());

            if(shader.code.empty())
                return {.error = std::move(shader.log)};

            result.cached &= shader.cached;
            (*result.program).*pass.shader = gpu::Shader(std::move(shader.code));
        }

        return result;
    }
} //namespace vlx::editor

#ifndef VLX_EDITOR_MATERIAL_COMPILER_HPP
#define VLX_EDITOR_MATERIAL_COMPILER_HPP

#include "shader/shader_compiler.hpp"

#include "engine/assets/shader_cache.hpp"
#include "engine/assets/shader_plan.hpp"
#include "engine/material_program.hpp"

#include "vellumix/core/thread_pool.hpp"

#include <cstdint>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vlx::editor
{
    struct CompiledMaterial
    {
        std::shared_ptr<const engine::MaterialProgram> program;
        std::string error;
        std::string log;
        std::optional<uint32_t> errorStep;
        bool cached{false};
    };

    class MaterialCompiler
    {
    public:
        class Job
        {
        public:
            explicit Job(engine::assets::ShaderPlan plan);

            const engine::assets::ShaderPlan& getPlan() const;
            const std::optional<CompiledMaterial>& getResult() const;

        private:
            friend class MaterialCompiler;

            engine::assets::ShaderPlan m_plan;
            std::filesystem::path m_cache;
            std::optional<CompiledMaterial> m_result;
        };

        MaterialCompiler(core::ThreadPool& threadPool, const std::filesystem::path& sources);
        MaterialCompiler(const MaterialCompiler&) = delete;
        MaterialCompiler& operator=(const MaterialCompiler&) = delete;

        std::shared_ptr<const Job> compile(const engine::assets::ShaderGraph& graph, const std::filesystem::path& cacheDirectory);
        void update();

        static CompiledMaterial compileNow(const ShaderCompiler& compiler, const engine::assets::ShaderCache& cache, const engine::assets::ShaderPlan& plan);

    private:
        struct Running
        {
            std::shared_ptr<Job> job;
            std::future<CompiledMaterial> result;
        };

        core::ThreadPool& m_threadPool;
        std::shared_ptr<const ShaderCompiler> m_compiler;
        std::vector<std::shared_ptr<Job>> m_waiting;
        std::optional<Running> m_running;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MATERIAL_COMPILER_HPP

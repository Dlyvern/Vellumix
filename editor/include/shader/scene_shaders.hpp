#ifndef VLX_EDITOR_SCENE_SHADERS_HPP
#define VLX_EDITOR_SCENE_SHADERS_HPP

#include "shader/shader_compiler.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/shader_cache.hpp"
#include "engine/scene_programs.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/shader.hpp"

#include <deque>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vlx::editor
{
    class SceneShaders
    {
    public:
        using UsedShaders = std::unordered_map<std::string, engine::assets::AssetId>;

        struct Result
        {
            std::optional<engine::SceneProgram> program;
            std::string error;
            bool cached{false};
        };

        SceneShaders(core::ThreadPool& threadPool, const std::filesystem::path& sources, const engine::assets::AssetDatabase& database, engine::ScenePrograms& programs);
        SceneShaders(const SceneShaders&) = delete;
        SceneShaders& operator=(const SceneShaders&) = delete;

        void setUsed(const UsedShaders& used);
        void showSaved(const std::filesystem::path& material);
        void update();
        bool isCompiling() const;
        engine::ProgramMaker getProgramMaker() const;

        static Result compile(const ShaderCompiler& compiler, const engine::assets::ShaderCache& cache, const engine::assets::MaterialPath& material, const std::string& setup);

        std::function<bool(const engine::assets::MaterialFile&, engine::ProgramId)> canShow;
        std::function<void(const std::filesystem::path&)> onReady;
        std::function<void(const gpu::Shader&)> onUnused;

    private:
        struct Saved
        {
            std::string setup;
            engine::assets::MaterialFile file;
        };

        struct Job
        {
            std::string setup;
            std::filesystem::path material;
            std::future<Result> result;
        };

        void addSaved(const std::filesystem::path& material);
        void finishJobs();
        void showReady();
        void startJobs();
        void request(const std::string& setup, const std::filesystem::path& material);
        bool isSaved(const std::string& setup) const;
        bool isUsed(const gpu::Shader& shader) const;

        core::ThreadPool& m_threadPool;
        const engine::assets::AssetDatabase& m_database;
        engine::ScenePrograms& m_programs;
        std::shared_ptr<const ShaderCompiler> m_compiler;

        std::deque<Job> m_waiting;
        std::vector<Job> m_running;
        std::unordered_map<std::filesystem::path, Saved> m_saved;
        std::unordered_set<std::string> m_failed;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SCENE_SHADERS_HPP

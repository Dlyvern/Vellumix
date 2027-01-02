#ifndef VLX_ENGINE_GAME_PACKER_HPP
#define VLX_ENGINE_GAME_PACKER_HPP

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/scene_programs.hpp"
#include "engine/script/script_materials.hpp"

#include "vellumix/core/thread_pool.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <future>
#include <mutex>
#include <span>
#include <string>
#include <vector>

namespace vlx::engine
{
    struct PackScene;
    class PackWriter;

    struct PackContents
    {
        size_t modelCount{0};
        size_t materialCount{0};
        size_t textureCount{0};
        size_t shaderCount{0};
        size_t brokenMaterialCount{0};
        size_t missingCount{0};
        size_t farCellCount{0};
        uint32_t lightPlaceCount{0};
        uint64_t modelBytes{0};
        uint64_t textureBytes{0};
        uint64_t shaderBytes{0};
        uint64_t farBytes{0};
        uint64_t lightBytes{0};
        uint64_t totalBytes{0};
        bool hasCamera{false};
    };

    class GamePacker
    {
    public:
        enum class Problem
        {
            None,
            Cancelled,
            SceneUnreadable,
            DiskFull,
            NotWritten
        };

        struct Job
        {
            assets::AssetId startScene;
            std::filesystem::path file;
            bool includesLight{true};
            std::filesystem::path settings;
            std::vector<std::string> libraries;
            ProgramMaker makeProgram;
            script::ScriptMaterials materials;
        };

        struct Result
        {
            Problem problem{Problem::None};
            PackContents contents;
            uint64_t neededBytes{0};
            uint64_t freeBytes{0};
        };

        GamePacker(core::ThreadPool& threadPool, const assets::AssetDatabase& database, Job job);
        ~GamePacker();
        GamePacker(const GamePacker&) = delete;
        GamePacker& operator=(const GamePacker&) = delete;

        void cancel();
        bool isBusy() const;
        Result take();

        std::string getStep() const;
        float getFraction() const;

    private:
        struct Model;
        struct Texture;
        struct Program;
        struct Plan;

        Result pack();
        std::vector<assets::AssetId> findModels(const PackScene& scene) const;
        void planModels(std::span<const assets::AssetId> models, Plan& plan);
        bool readModel(Model& model, float share);
        static uint32_t addTexture(Plan& plan, Texture texture);
        static void addPrograms(Plan& plan, const Model& model);
        void makeFarVersions(const std::filesystem::path& path, const PackScene& scene);
        void planFarVersions(const PackScene& scene, Plan& plan) const;
        void planTextures(Plan& plan);
        void measure(Texture& texture) const;

        bool writePrograms(const Plan& plan, PackWriter& writer, PackContents& contents);
        bool writeModels(Plan& plan, PackWriter& writer, PackContents& contents);
        bool writeTextures(const Plan& plan, PackWriter& writer, PackContents& contents);
        bool writeFarVersions(const Plan& plan, PackWriter& writer, PackContents& contents);
        bool writeLight(const Plan& plan, PackWriter& writer, PackContents& contents);

        void setStep(std::string step);
        void addProgress(double cost, const Plan& plan);

        core::ThreadPool& m_threadPool;
        const assets::AssetDatabase m_database;
        const Job m_job;

        std::atomic<bool> m_cancelled{false};
        std::atomic<float> m_fraction{0.0f};
        double m_doneCost{0.0};
        mutable std::mutex m_mutex;
        std::string m_step;
        std::future<Result> m_work;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_GAME_PACKER_HPP

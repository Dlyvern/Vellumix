#ifndef VLX_ENGINE_LOOK_PIPELINES_HPP
#define VLX_ENGINE_LOOK_PIPELINES_HPP

#include "draw_list.hpp"
#include "program_pipelines.hpp"

#include "engine/asset_store.hpp"
#include "engine/scene_programs.hpp"
#include "engine/when_missing.hpp"

#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/gpu/shader.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    struct MeshLook
    {
        ProgramId program;
        bool masked{false};
        bool subsurface{false};
        bool sways{false};
        bool translucent{false};
        bool decal{false};
        bool ground{false};

        bool operator==(const MeshLook&) const = default;
    };
} //namespace vlx::engine

template<>
struct std::hash<vlx::engine::MeshLook>
{
    size_t operator()(const vlx::engine::MeshLook& look) const noexcept
    {
        const uint64_t flags = uint64_t(look.masked) | uint64_t(look.subsurface) << 1 | uint64_t(look.sways) << 2 | uint64_t(look.translucent) << 3 | uint64_t(look.decal) << 4 | uint64_t(look.ground) << 5;
        return std::hash<uint64_t>{}(uint64_t(look.program.generation) << 38 | uint64_t(look.program.index) << 6 | flags);
    }
};

namespace vlx::engine
{
    class LookPipelines
    {
    public:
        LookPipelines(gpu::Device& device, const ScenePrograms& programs);

        void addSolid(const ProgramPipelines& pipelines);
        void addTranslucent(const MeshPipelines& pipelines);
        void addTranslucent(const ProgramPipelines& pipelines);
        void addDecal(const ProgramPipelines& pipelines);

        void prepareNormalLooks();
        void update();

        bool prepare(const MeshLook& look);

        void setLoading(bool loading);
        void setWhenMissing(WhenMissing whenMissing);
        WhenMissing getWhenMissing() const;

        bool canShow(const MeshLook& look, MaterialId material);
        std::vector<MaterialId> takeMaterialsNotReady();

        bool isWaiting() const;
        uint64_t getRevision() const;

    private:
        struct Set
        {
            const MeshPipelines* pipelines{nullptr};
            ProgramPipelines::ShaderMember shader{nullptr};
        };

        struct KnownLook
        {
            std::vector<gpu::GraphicsPipelineDesc> missing;
            bool isReported{false};
        };

        const std::vector<Set>& getSets(const MeshLook& look) const;
        gpu::GraphicsPipelineDesc makePipeline(const Set& set, const MeshLook& look) const;
        std::vector<gpu::GraphicsPipelineDesc> findMissing(const MeshLook& look, gpu::PipelinePriority priority) const;
        void removeOldLooks();

        gpu::Device& m_device;
        const ScenePrograms& m_programs;
        std::vector<Set> m_solid;
        std::vector<Set> m_translucent;
        std::vector<Set> m_decal;
        std::unordered_map<MeshLook, KnownLook> m_looks;
        std::vector<MaterialId> m_materialsNotReady;
        size_t m_waitingLooks{0};
        uint64_t m_programRevision{0};
        uint64_t m_revision{0};
        WhenMissing m_whenMissing{WhenMissing::Wait};
        bool m_isLoading{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_LOOK_PIPELINES_HPP

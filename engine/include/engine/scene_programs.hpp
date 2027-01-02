#ifndef VLX_ENGINE_SCENE_PROGRAMS_HPP
#define VLX_ENGINE_SCENE_PROGRAMS_HPP

#include "engine/assets/material_data.hpp"
#include "engine/assets/material_path.hpp"
#include "engine/assets/shader_plan.hpp"

#include "vellumix/core/handle.hpp"
#include "vellumix/core/pool.hpp"
#include "vellumix/gpu/shader.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    using ProgramId = core::Handle<struct ProgramTag>;

    struct SceneProgram
    {
        std::string setup;
        size_t valueCount{0};
        bool hasSubsurface{false};
        bool hasRoughness{false};
        bool movesHoles{false};

        gpu::Shader lit;
        gpu::Shader surface;
        gpu::Shader surfaceWithSubsurface;
        gpu::Shader probeLook;

        gpu::Shader cutOut;
        gpu::Shader cutOutMotion;
        gpu::Shader cutOutMask;

        gpu::Shader translucent;
        gpu::Shader translucentAsSolid;
        gpu::Shader translucentMotion;
        gpu::Shader backgroundScatter;

        gpu::Shader decal;

        static std::string makeSetup(const assets::ShaderPlan& plan, assets::AlphaMode surface);
    };

    using ProgramMaker = std::function<std::optional<SceneProgram>(const assets::MaterialPath& material, const std::string& setup)>;

    class ScenePrograms
    {
    public:
        ProgramId add(SceneProgram program);
        void remove(ProgramId id);

        const SceneProgram* get(ProgramId id) const;
        ProgramId find(const std::string& setup) const;
        std::vector<ProgramId> getAll() const;
        uint64_t getRevision() const;

        static uint64_t readShaderVersion();

    private:
        core::Pool<SceneProgram, ProgramId> m_programs;
        std::unordered_map<std::string, ProgramId> m_bySetup;
        uint64_t m_revision{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_PROGRAMS_HPP

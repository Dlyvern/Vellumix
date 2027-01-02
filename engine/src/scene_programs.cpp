#include "engine/scene_programs.hpp"

#include "mesh_gpu_data.hpp"

#include "vellumix/core/hash.hpp"
#include "vellumix/gpu/shader_file.hpp"

#include <string_view>
#include <utility>

namespace vlx::engine
{
    std::string SceneProgram::makeSetup(const assets::ShaderPlan& plan, assets::AlphaMode surface)
    {
        switch(surface)
        {
            case assets::AlphaMode::Translucent: return "translucent\n" + plan.getSetup();
            case assets::AlphaMode::Decal: return "decal\n" + plan.getSetup();
            default: return plan.getSetup();
        }
    }

    ProgramId ScenePrograms::add(SceneProgram program)
    {
        const std::string setup = program.setup;
        remove(find(setup));

        const ProgramId id = m_programs.add(std::move(program));
        m_bySetup.emplace(setup, id);
        ++m_revision;
        return id;
    }

    void ScenePrograms::remove(ProgramId id)
    {
        const SceneProgram* program = get(id);

        if(!program)
            return;

        m_bySetup.erase(program->setup);
        m_programs.remove(id);
        ++m_revision;
    }

    const SceneProgram* ScenePrograms::get(ProgramId id) const
    {
        return m_programs.get(id);
    }

    ProgramId ScenePrograms::find(const std::string& setup) const
    {
        const auto found = m_bySetup.find(setup);
        return found != m_bySetup.end() ? found->second : ProgramId{};
    }

    std::vector<ProgramId> ScenePrograms::getAll() const
    {
        std::vector<ProgramId> programs;
        programs.reserve(m_bySetup.size());

        for(const auto& [setup, id] : m_bySetup)
            programs.push_back(id);

        return programs;
    }

    uint64_t ScenePrograms::getRevision() const
    {
        return m_revision;
    }

    uint64_t ScenePrograms::readShaderVersion()
    {
        core::Hash version;
        version.add(sizeof(MaterialGpuData));
        version.add(sizeof(BoxValueGpuData));

        for(const std::string_view shader : {"static_mesh.vert", "static_mesh.frag", "static_mesh_surface.frag", "static_mesh_subsurface.frag", "probe_look.frag", "shadow_masked.frag", "object_motion.vert", "object_motion.frag", "static_mesh_translucent.frag", "translucent_motion.vert", "translucent_motion.frag", "background_scatter.frag", "decal.vert", "decal.frag"})
            version.add(gpu::loadShader(shader).getId());

        return version.get();
    }
} //namespace vlx::engine

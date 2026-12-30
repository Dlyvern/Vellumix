#ifndef VLX_ENGINE_PROGRAM_PIPELINES_HPP
#define VLX_ENGINE_PROGRAM_PIPELINES_HPP

#include "draw_list.hpp"

#include "engine/scene_programs.hpp"

#include <vector>

namespace vlx::engine
{
    class ProgramPipelines
    {
    public:
        using ShaderMember = gpu::Shader SceneProgram::*;

        ProgramPipelines() = default;
        ProgramPipelines(MeshPipelines normal, ShaderMember shader);

        template<typename Draws>
        void update(const Draws& draws, const ScenePrograms& programs)
        {
            removeOld(programs);

            for(const auto& draw : draws)
                add(draw.program, programs);
        }

        const MeshPipelines& getNormal() const;
        const MeshPipelines& get(ProgramId program) const;
        ShaderMember getShader() const;

    private:
        struct Entry
        {
            ProgramId program;
            MeshPipelines pipelines;
        };

        void removeOld(const ScenePrograms& programs);
        void add(ProgramId id, const ScenePrograms& programs);

        MeshPipelines m_normal;
        ShaderMember m_shader{&SceneProgram::lit};
        std::vector<Entry> m_entries;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROGRAM_PIPELINES_HPP

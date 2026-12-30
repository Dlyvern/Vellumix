#include "program_pipelines.hpp"

#include <utility>

namespace vlx::engine
{
    ProgramPipelines::ProgramPipelines(MeshPipelines normal, ShaderMember shader) : m_normal(std::move(normal)), m_shader(shader)
    {

    }

    void ProgramPipelines::removeOld(const ScenePrograms& programs)
    {
        for(Entry& entry : m_entries)
        {
            if(entry.program.valid() && !programs.get(entry.program))
                entry = {};
        }
    }

    void ProgramPipelines::add(ProgramId id, const ScenePrograms& programs)
    {
        const SceneProgram* program = programs.get(id);

        if(!program || (program->*m_shader).empty())
            return;

        if(id.index >= m_entries.size())
            m_entries.resize(id.index + 1);

        Entry& entry = m_entries[id.index];

        if(entry.program == id)
            return;

        entry = {id, m_normal};
        entry.pipelines.setFragmentShader(program->*m_shader);
    }

    const MeshPipelines& ProgramPipelines::getNormal() const
    {
        return m_normal;
    }

    const MeshPipelines& ProgramPipelines::get(ProgramId program) const
    {
        const bool isKnown = program.valid() && program.index < m_entries.size() && m_entries[program.index].program == program;
        return isKnown ? m_entries[program.index].pipelines : m_normal;
    }

    ProgramPipelines::ShaderMember ProgramPipelines::getShader() const
    {
        return m_shader;
    }
} //namespace vlx::engine

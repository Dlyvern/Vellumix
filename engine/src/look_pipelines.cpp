#include "look_pipelines.hpp"

#include <utility>

namespace vlx::engine
{
    LookPipelines::LookPipelines(gpu::Device& device, const ScenePrograms& programs) : m_device(device), m_programs(programs)
    {

    }

    void LookPipelines::addSolid(const ProgramPipelines& pipelines)
    {
        m_solid.push_back({&pipelines.getNormal(), pipelines.getShader()});
    }

    void LookPipelines::addTranslucent(const MeshPipelines& pipelines)
    {
        m_translucent.push_back({&pipelines, nullptr});
    }

    void LookPipelines::addTranslucent(const ProgramPipelines& pipelines)
    {
        m_translucent.push_back({&pipelines.getNormal(), pipelines.getShader()});
    }

    void LookPipelines::addDecal(const ProgramPipelines& pipelines)
    {
        m_decal.push_back({&pipelines.getNormal(), pipelines.getShader()});
    }

    void LookPipelines::prepareNormalLooks()
    {
        for(const bool sways : {false, true})
        {
            for(const bool subsurface : {false, true})
            {
                for(const bool masked : {false, true})
                    findMissing({{}, masked, subsurface, sways, false}, gpu::PipelinePriority::Normal);
            }

            findMissing({{}, false, false, sways, true}, gpu::PipelinePriority::Normal);
        }

        findMissing({.decal = true}, gpu::PipelinePriority::Normal);
        findMissing({.ground = true}, gpu::PipelinePriority::Normal);
    }

    void LookPipelines::update()
    {
        removeOldLooks();

        if(m_waitingLooks == 0)
            return;

        for(auto& [look, known] : m_looks)
        {
            if(known.missing.empty())
                continue;

            known.missing = findMissing(look, gpu::PipelinePriority::High);

            if(!known.missing.empty())
                continue;

            --m_waitingLooks;
            ++m_revision;
        }
    }

    bool LookPipelines::prepare(const MeshLook& look)
    {
        const auto [place, isNew] = m_looks.try_emplace(look);
        KnownLook& known = place->second;

        if(isNew)
        {
            known.missing = findMissing(look, gpu::PipelinePriority::High);
            m_waitingLooks += known.missing.empty() ? 0 : 1;
        }

        return known.missing.empty();
    }

    void LookPipelines::setLoading(bool loading)
    {
        m_isLoading = loading;
    }

    void LookPipelines::setWhenMissing(WhenMissing whenMissing)
    {
        m_whenMissing = whenMissing;
    }

    WhenMissing LookPipelines::getWhenMissing() const
    {
        return m_whenMissing;
    }

    bool LookPipelines::canShow(const MeshLook& look, MaterialId material)
    {
        if(prepare(look))
            return true;

        if(m_isLoading)
            return false;

        if(!std::exchange(m_looks.at(look).isReported, true))
            m_materialsNotReady.push_back(material);

        return m_whenMissing == WhenMissing::Wait;
    }

    std::vector<MaterialId> LookPipelines::takeMaterialsNotReady()
    {
        return std::exchange(m_materialsNotReady, {});
    }

    bool LookPipelines::isWaiting() const
    {
        return m_waitingLooks > 0;
    }

    uint64_t LookPipelines::getRevision() const
    {
        return m_revision;
    }

    const std::vector<LookPipelines::Set>& LookPipelines::getSets(const MeshLook& look) const
    {
        if(look.decal)
            return m_decal;

        return look.translucent ? m_translucent : m_solid;
    }

    gpu::GraphicsPipelineDesc LookPipelines::makePipeline(const Set& set, const MeshLook& look) const
    {
        gpu::GraphicsPipelineDesc pipeline = set.pipelines->get(look.masked, look.subsurface, look.sways, look.ground);
        const SceneProgram* program = set.shader ? m_programs.get(look.program) : nullptr;

        if(program && !(program->*set.shader).empty() && !pipeline.fragmentShader.empty())
            pipeline.fragmentShader = program->*set.shader;

        return pipeline;
    }

    std::vector<gpu::GraphicsPipelineDesc> LookPipelines::findMissing(const MeshLook& look, gpu::PipelinePriority priority) const
    {
        std::vector<gpu::GraphicsPipelineDesc> missing;

        for(const Set& set : getSets(look))
        {
            gpu::GraphicsPipelineDesc pipeline = makePipeline(set, look);
            m_device.preparePipeline(pipeline, priority);

            if(!m_device.isPipelineReady(pipeline))
                missing.push_back(std::move(pipeline));
        }

        return missing;
    }

    void LookPipelines::removeOldLooks()
    {
        if(m_programs.getRevision() == m_programRevision)
            return;

        m_programRevision = m_programs.getRevision();

        std::erase_if(m_looks, [this](const auto& place)
        {
            const auto& [look, known] = place;

            if(!look.program.valid() || m_programs.get(look.program))
                return false;

            if(!known.missing.empty())
            {
                --m_waitingLooks;
                ++m_revision;
            }

            return true;
        });
    }
} //namespace vlx::engine

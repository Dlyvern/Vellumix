#include "engine/material_preview.hpp"

#include "engine/assets/shader_plan.hpp"

#include "load_budget.hpp"
#include "model_textures.hpp"

#include <cmath>
#include <utility>

namespace vlx::engine
{
    static constexpr const char* k_materialName = "Preview";

    math::Vec3 PreviewLight::getDirection() const
    {
        const float around = math::radians(direction);
        const float up = math::radians(height);

        return {std::sin(around) * std::cos(up), std::sin(up), std::cos(around) * std::cos(up)};
    }

    MaterialPreview::MaterialPreview(gpu::Device& device, core::ThreadPool& threadPool, const assets::AssetDatabase& database) : m_device(device), m_threadPool(threadPool), m_database(database)
    {

    }

    MaterialPreview::~MaterialPreview()
    {
        setProgram(nullptr);
    }

    void MaterialPreview::open(const assets::MaterialFile& material, std::shared_ptr<const MaterialProgram> program)
    {
        assets::ModelData source;
        source.materialsData.emplace_back().name = k_materialName;

        m_assets.clear();
        m_model = {};

        MaterialTextures textures(m_database, source, {}, applyProgram(material, std::move(program)), MaterialTextures::Purpose::Preview);
        m_textures = std::make_unique<ModelTextures>(m_device, m_assets, m_threadPool, m_database, std::move(textures), nullptr);
        m_textures->setMaximumSize(m_maximumTextureSize);
    }

    void MaterialPreview::setMaterial(const assets::MaterialFile& material, std::shared_ptr<const MaterialProgram> program)
    {
        if(m_model.materials.empty())
        {
            open(material, std::move(program));
            return;
        }

        m_textures->setMaterials({}, applyProgram(material, std::move(program)));
        m_textures->applyTo(m_model);
        m_isOutdated = true;
    }

    assets::MaterialFiles MaterialPreview::applyProgram(const assets::MaterialFile& material, std::shared_ptr<const MaterialProgram> program)
    {
        const bool fits = program && material.shader && assets::ShaderPlan(*material.shader).getSetup() == program->setup;
        setProgram(fits ? std::move(program) : nullptr);

        assets::MaterialFiles files{{k_materialName, material}};

        if(!m_program)
            files.at(k_materialName).shader.reset();

        return files;
    }

    void MaterialPreview::setProgram(std::shared_ptr<const MaterialProgram> program)
    {
        const bool isReplaced = m_program && (!program || program->preview != m_program->preview);

        if(isReplaced)
            m_device.destroyPipelines(m_program->preview);

        m_program = std::move(program);
    }

    void MaterialPreview::setLook(const PreviewLook& look)
    {
        if(look == m_look)
            return;

        m_look = look;
        m_isOutdated = true;
    }

    void MaterialPreview::setSize(gpu::Extent2D size)
    {
        if(size.width == m_size.width && size.height == m_size.height)
            return;

        m_size = size;
        m_isOutdated = true;
    }

    void MaterialPreview::setMaximumTextureSize(uint32_t size)
    {
        m_maximumTextureSize = size;

        if(m_textures)
            m_textures->setMaximumSize(size);
    }

    void MaterialPreview::update()
    {
        if(!m_textures)
            return;

        LoadBudget budget = LoadBudget::ofOneFrame(m_device.getUploadRoom());

        if(m_model.materials.empty())
        {
            if(!m_textures->addSmallVersions(m_model, budget))
                return;

            m_isOutdated = true;
        }

        if(m_textures->isComplete())
            return;

        if(m_textures->hasTaken() || m_textures->takeNext(false))
            m_textures->uploadTaken(budget);

        const uint64_t revision = m_assets.getRevision();
        m_textures->showArrived(m_model);
        m_isOutdated |= m_assets.getRevision() != revision;
    }

    bool MaterialPreview::isComplete() const
    {
        return !m_model.materials.empty() && m_textures->isComplete();
    }

    bool MaterialPreview::isDrawn() const
    {
        return !m_isOutdated;
    }

    const gpu::Texture* MaterialPreview::getPicture() const
    {
        return m_picture.get();
    }

    gpu::Extent2D MaterialPreview::getPictureSize() const
    {
        return m_pictureSize;
    }
} //namespace vlx::engine

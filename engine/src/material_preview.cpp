#include "engine/material_preview.hpp"

#include "load_budget.hpp"
#include "model_textures.hpp"

#include <cmath>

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

    MaterialPreview::~MaterialPreview() = default;

    void MaterialPreview::open(const assets::MaterialFile& material)
    {
        constexpr bool k_savesCombined = false;

        assets::ModelData source;
        source.materialsData.emplace_back().name = k_materialName;

        m_assets.clear();
        m_model = {};
        m_textures = std::make_unique<ModelTextures>(m_device, m_assets, m_threadPool, m_database, source, assets::ImportSettings{}, assets::MaterialFiles{{k_materialName, material}}, k_savesCombined);
    }

    void MaterialPreview::setMaterial(const assets::MaterialFile& material)
    {
        if(m_model.materials.empty())
        {
            open(material);
            return;
        }

        m_textures->setMaterials({}, {{k_materialName, material}});
        m_textures->applyTo(m_model);
        m_isOutdated = true;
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

    const gpu::Texture* MaterialPreview::getPicture() const
    {
        return m_picture.get();
    }

    gpu::Extent2D MaterialPreview::getPictureSize() const
    {
        return m_pictureSize;
    }
} //namespace vlx::engine

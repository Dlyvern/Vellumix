#include "engine/components/own_materials.hpp"

#include <utility>

namespace vlx::engine::components
{
    void OwnMaterials::set(std::string_view modelMaterial, assets::AssetReference file)
    {
        m_files.insert_or_assign(std::string(modelMaterial), std::move(file));
    }

    void OwnMaterials::reset(std::string_view modelMaterial)
    {
        if(const auto found = m_files.find(modelMaterial); found != m_files.end())
            m_files.erase(found);
    }

    const assets::AssetReference* OwnMaterials::find(std::string_view modelMaterial) const
    {
        const auto found = m_files.find(modelMaterial);
        return found != m_files.end() ? &found->second : nullptr;
    }

    const OwnMaterials::Files& OwnMaterials::getFiles() const
    {
        return m_files;
    }

    bool OwnMaterials::isEmpty() const
    {
        return m_files.empty();
    }

    MaterialId OwnMaterials::replace(MaterialId modelMaterial, const AssetStore& assets) const
    {
        const Material* material = assets.get(modelMaterial);
        const assets::AssetReference* file = material ? find(material->name) : nullptr;
        const MaterialId own = file ? assets.findMaterial(file->asset) : MaterialId{};

        return own.valid() ? own : modelMaterial;
    }
} //namespace vlx::engine::components

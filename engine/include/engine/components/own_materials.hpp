#ifndef VLX_ENGINE_COMPONENTS_OWN_MATERIALS_HPP
#define VLX_ENGINE_COMPONENTS_OWN_MATERIALS_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/asset_reference.hpp"

#include <functional>
#include <map>
#include <string>
#include <string_view>

namespace vlx::engine::components
{
    class OwnMaterials
    {
    public:
        using Files = std::map<std::string, assets::AssetReference, std::less<>>;

        void set(std::string_view modelMaterial, assets::AssetReference file);
        void reset(std::string_view modelMaterial);

        const assets::AssetReference* find(std::string_view modelMaterial) const;
        const Files& getFiles() const;
        bool isEmpty() const;

        MaterialId replace(MaterialId modelMaterial, const AssetStore& assets) const;

        bool operator==(const OwnMaterials&) const = default;

    private:
        Files m_files;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_OWN_MATERIALS_HPP

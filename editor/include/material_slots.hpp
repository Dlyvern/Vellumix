#ifndef VLX_EDITOR_MATERIAL_SLOTS_HPP
#define VLX_EDITOR_MATERIAL_SLOTS_HPP

#include "asset_pictures.hpp"
#include "property_list.hpp"
#include "scene_selection.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_reference.hpp"
#include "engine/model_loader.hpp"
#include "engine/scene.hpp"

#include "vellumix/ui/widget.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

namespace vlx::editor
{
    class MaterialSlots : public ui::Widget
    {
    public:
        MaterialSlots(SceneSelection& selection, const engine::AssetStore& assets, engine::ModelLoader& models, const engine::assets::AssetDatabase& database, AssetPictures& pictures);

        void update();
        bool isEmpty() const;

        std::function<void(const std::filesystem::path&)> onOpened;

    private:
        struct Slot
        {
            engine::MaterialId modelMaterial;
            std::string name;
            std::string label;
            std::string hint;
            std::string emptyText;
            std::string resetHint;
        };

        void showMesh(engine::MeshId id);
        void addRow(const Slot& slot);

        engine::Entity getEntity() const;
        const engine::assets::AssetReference* findChoice(const std::string& name) const;
        std::optional<std::filesystem::path> findFile(const Slot& slot) const;
        std::optional<std::filesystem::path> findModelFile(const Slot& slot) const;
        std::string getText(const Slot& slot) const;

        void choose(const Slot& slot, const std::filesystem::path& file);
        void reset(const std::string& name);

        SceneSelection& m_selection;
        const engine::AssetStore& m_assets;
        engine::ModelLoader& m_models;
        const engine::assets::AssetDatabase& m_database;
        AssetPictures& m_pictures;

        const engine::Entity m_entity;
        engine::MeshId m_mesh;
        PropertyList* m_list{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MATERIAL_SLOTS_HPP

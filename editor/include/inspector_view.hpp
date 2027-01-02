#ifndef VLX_EDITOR_INSPECTOR_VIEW_HPP
#define VLX_EDITOR_INSPECTOR_VIEW_HPP

#include "asset_pictures.hpp"
#include "collider_fit.hpp"
#include "history/history.hpp"
#include "light_probe_fill.hpp"
#include "material_slots.hpp"
#include "property_list.hpp"
#include "scene_selection.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_reference.hpp"
#include "engine/components/transform.hpp"
#include "engine/model_loader.hpp"
#include "engine/scene.hpp"
#include "engine/script/script_registry.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/ui/icon_function.hpp"
#include "vellumix/ui/widget.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <unordered_set>
#include <vector>

namespace vlx::ui
{
    class Label;
    class Menu;
    class MenuItem;
    class ScrollArea;
    class Section;
    class TextField;
} //namespace vlx::ui

namespace vlx::editor
{
    class InspectorView : public ui::Widget
    {
    public:
        InspectorView(SceneSelection& selection, engine::AssetStore& assets, engine::ModelLoader& models, const engine::assets::AssetDatabase& database, AssetPictures& pictures, const engine::script::ScriptRegistry& registry, history::History& history, LightProbeFill& probeFill);

        void setScriptsLocked(bool locked);
        void setScriptsBuilding(bool building);
        void addScript(const std::string& name);

        void update();

        std::function<void(engine::Entity)> onNameChanged;
        std::function<void(const std::filesystem::path&)> onMaterialOpened;
        std::function<void()> onNewScriptRequested;

    private:
        void showEntity(engine::Entity entity, uint32_t found);
        void addHeader();
        void addTransform();
        void addAlwaysLoaded(PropertyList& list);
        void addStaticMesh();
        void addReceivesDecals(PropertyList& list);
        void addMaterials();
        void addCamera();
        void addDirectionalLight();
        void addPointLight();
        void addSpotLight();
        void addSky();
        void addLightProbes();
        void addProbeFill(PropertyList& list);
        void addFog();
        void addWind();
        void addTerrain();
        void addTerrainGenerator();
        void addTerrainShape();
        void addPostProcessVolume();
        void addDecal();
        void addDecalMaterial(PropertyList& list);
        std::string findDecalProblem(const engine::assets::AssetReference& material) const;
        void addLifeSpan();
        void addRigidBody();
        void addBoxCollider();
        void addSphereCollider();
        void addCapsuleCollider();
        void addCharacter();
        void addScripts();
        void addComponentButton();
        void fillComponentMenu(ui::Menu& menu);
        void fillScriptMenu(ui::Menu& menu);

        const std::vector<std::string>& getScripts(engine::Entity entity) const;
        void removeScript(size_t index);

        ui::Section& addSection(const std::string& title, ui::IconFunction icon);
        ui::Section& addSection(ui::Widget& parent, const std::string& title, ui::IconFunction icon);
        PropertyList& addProperties(ui::Section& section);

        template<typename Component>
        ui::Section& addRemovableSection(const std::string& title, ui::IconFunction icon);

        template<typename Component>
        ui::MenuItem& addMenuItem(ui::Menu& menu, std::string text, std::string obstacle, Component value = {});

        template<typename Component, typename T>
        Property<T> bind(T Component::* member);

        template<typename Collider>
        void addSurface(PropertyList& list);

        ColliderFit fitCollider() const;
        static bool hasCollider(engine::Entity entity);

        engine::components::Transform getTransform(engine::Entity entity) const;
        void setTransform(engine::Entity entity, const engine::components::Transform& transform);
        void syncRotation(engine::Entity entity);
        void scale(engine::Entity entity, math::Vec3 value);

        SceneSelection& m_selection;
        engine::AssetStore& m_assets;
        engine::ModelLoader& m_models;
        const engine::assets::AssetDatabase& m_database;
        AssetPictures& m_pictures;
        const engine::script::ScriptRegistry& m_registry;
        history::History& m_history;
        LightProbeFill& m_probeFill;

        engine::Entity m_entity;
        uint32_t m_components{0};
        std::vector<std::string> m_scripts;
        bool m_scriptsLocked{false};
        bool m_scriptsBuilding{false};
        bool m_outdated{false};

        engine::Entity m_rotationEntity;
        math::Quat m_rotationSource{1.0f, 0.0f, 0.0f, 0.0f};
        math::Vec3 m_rotationDegrees{0.0f};
        bool m_uniformScale{false};

        ui::Label* m_placeholder{nullptr};
        ui::ScrollArea* m_area{nullptr};
        ui::Widget* m_content{nullptr};
        ui::TextField* m_name{nullptr};
        ui::Section* m_materialSection{nullptr};
        MaterialSlots* m_materials{nullptr};
        std::vector<PropertyList*> m_lists;
        std::unordered_set<std::string> m_closedSections;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_INSPECTOR_VIEW_HPP

#ifndef VLX_EDITOR_INSPECTOR_VIEW_HPP
#define VLX_EDITOR_INSPECTOR_VIEW_HPP

#include "history/history.hpp"
#include "property_list.hpp"
#include "scene_selection.hpp"

#include "engine/asset_store.hpp"
#include "engine/components/transform.hpp"
#include "engine/scene.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/ui/icon_function.hpp"
#include "vellumix/ui/widget.hpp"

#include <cstdint>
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
        InspectorView(SceneSelection& selection, engine::AssetStore& assets, history::History& history);

        void update();

        std::function<void(engine::Entity)> onNameChanged;

    private:
        void showEntity(engine::Entity entity, uint32_t found);
        void addHeader();
        void addTransform();
        void addStaticMesh();
        void addDirectionalLight();
        void addPointLight();
        void addSpotLight();
        void addSky();
        void addLightProbes();
        void addComponentButton();
        void fillComponentMenu(ui::Menu& menu);

        ui::Section& addSection(const std::string& title, ui::IconFunction icon);
        PropertyList& addProperties(ui::Section& section, float nameWidth);

        template<typename Component>
        ui::Section& addRemovableSection(const std::string& title, ui::IconFunction icon);

        template<typename Component>
        ui::MenuItem& addMenuItem(ui::Menu& menu, std::string text, std::string obstacle, Component value = {});

        template<typename Component, typename T>
        Property<T> bind(T Component::* member);

        engine::components::Transform getTransform(engine::Entity entity) const;
        void setTransform(engine::Entity entity, const engine::components::Transform& transform);
        void syncRotation(engine::Entity entity);
        void scale(engine::Entity entity, math::Vec3 value);

        SceneSelection& m_selection;
        engine::AssetStore& m_assets;
        history::History& m_history;

        engine::Entity m_entity;
        uint32_t m_components{0};

        engine::Entity m_rotationEntity;
        math::Quat m_rotationSource{1.0f, 0.0f, 0.0f, 0.0f};
        math::Vec3 m_rotationDegrees{0.0f};
        bool m_uniformScale{false};

        ui::Label* m_placeholder{nullptr};
        ui::ScrollArea* m_area{nullptr};
        ui::Widget* m_content{nullptr};
        ui::TextField* m_name{nullptr};
        std::vector<PropertyList*> m_lists;
        std::unordered_set<std::string> m_closedSections;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_INSPECTOR_VIEW_HPP

#ifndef VLX_EDITOR_INSPECTOR_PANEL_HPP
#define VLX_EDITOR_INSPECTOR_PANEL_HPP

#include "history/history.hpp"

#include "engine/asset_store.hpp"
#include "engine/scene.hpp"

#include "vellumix/math/math.hpp"

namespace vlx::editor
{
    class InspectorPanel
    {
    public:
        InspectorPanel(engine::AssetStore& assets, history::History& history);

        void draw(bool* open, engine::Entity selected);

    private:
        void drawHeader(engine::Entity entity);
        void drawTransform(engine::Entity entity);
        void drawStaticMesh(engine::Entity entity);
        void drawDirectionalLight(engine::Entity entity);
        void drawPointLight(engine::Entity entity);
        void drawSpotLight(engine::Entity entity);
        void drawSky(engine::Entity entity);
        void drawMeshField(engine::MeshId& mesh);
        void drawMeshPicker(engine::MeshId& mesh);
        void drawAddComponent(engine::Entity entity);
        void syncRotation(engine::Entity entity);

        engine::AssetStore& m_assets;
        history::History& m_history;

        engine::Entity m_rotationEntity;
        math::Quat m_rotationSource{1.0f, 0.0f, 0.0f, 0.0f};
        math::Vec3 m_rotationDegrees{0.0f};
        bool m_uniformScale{false};

        char m_meshSearch[128]{};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_INSPECTOR_PANEL_HPP

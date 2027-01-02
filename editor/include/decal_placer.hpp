#ifndef VLX_EDITOR_DECAL_PLACER_HPP
#define VLX_EDITOR_DECAL_PLACER_HPP

#include "scene_selection.hpp"
#include "surface_picker.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/camera.hpp"
#include "engine/components/transform.hpp"
#include "engine/model_loader.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/ui/drag_data.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace vlx::editor
{
    class DecalPlacer
    {
    public:
        DecalPlacer(SceneSelection& selection, const engine::AssetStore& assets, engine::ModelLoader& models, const engine::assets::AssetDatabase& database);

        void setCamera(const engine::Camera* camera);

        bool aim(const ui::DragData& data, math::Vec2 place);
        void drop(const ui::DragData& data, math::Vec2 place);
        void cancel();

        std::optional<math::Vec2> takeRequest();
        void finish(const SurfacePicker::Result& result);

        std::optional<math::Mat4> getBox() const;

    private:
        struct Decal
        {
            std::filesystem::path material;
            math::Vec3 size{1.0f};
            bool isDecal{false};
        };

        struct Dropped
        {
            math::Vec2 place{0.0f};
            uint32_t sceneSwitchCount{0};
        };

        bool hold(const ui::DragData& data);
        static std::vector<engine::assets::AssetReference> findPictures(const engine::assets::MaterialFile& material);
        math::Vec3 findSize(const engine::assets::MaterialFile& material) const;
        void create(const engine::components::Transform& transform);

        SceneSelection& m_selection;
        const engine::AssetStore& m_assets;
        engine::ModelLoader& m_models;
        const engine::assets::AssetDatabase& m_database;
        const engine::Camera* m_camera{nullptr};

        std::optional<Decal> m_decal;
        std::optional<math::Vec2> m_aimedPlace;
        std::optional<math::Vec2> m_request;
        std::optional<engine::components::Transform> m_shown;
        std::optional<Dropped> m_dropped;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_DECAL_PLACER_HPP

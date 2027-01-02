#ifndef VLX_EDITOR_VOLUME_OUTLINE_HPP
#define VLX_EDITOR_VOLUME_OUTLINE_HPP

#include "scene_selection.hpp"

#include "engine/camera.hpp"
#include "engine/components/decal.hpp"
#include "engine/components/post_process_volume.hpp"
#include "engine/components/terrain_shape.hpp"
#include "engine/post_process_box.hpp"
#include "engine/scene.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/theme.hpp"

#include <optional>
#include <vector>

namespace vlx::editor
{
    class VolumeOutline
    {
    public:
        explicit VolumeOutline(SceneSelection& selection);

        void setCamera(const engine::Camera* camera);
        void setDraggedDecal(const std::optional<math::Mat4>& box);

        bool update(math::Vec2 position, math::Vec2 size);
        void draw(ui::Canvas& canvas, const ui::Theme& theme) const;

    private:
        struct Line
        {
            math::Vec2 from{0.0f};
            math::Vec2 to{0.0f};

            bool operator==(const Line&) const = default;
        };

        struct Picture
        {
            math::Mat4 projection{1.0f};
            math::Vec2 position{0.0f};
            math::Vec2 size{0.0f};
            float nearest{0.0f};
        };

        struct Shape
        {
            std::vector<Line> box;
            std::vector<Line> fade;

            bool operator==(const Shape&) const = default;
        };

        Picture makePicture(math::Vec2 position, math::Vec2 size) const;

        static void addVolume(engine::Entity entity, const engine::components::PostProcessVolume& volume, const Picture& picture, Shape& shape);
        static void addDecal(const math::Mat4& box, const Picture& picture, Shape& shape);
        static void addTerrainShape(engine::Entity entity, const engine::components::TerrainShape& terrainShape, const Picture& picture, Shape& shape);

        static math::Mat4 getMatrix(const engine::PostProcessBox& box);
        static void addEdges(const math::Mat4& box, const Picture& picture, std::vector<Line>& lines);
        static void addLine(const math::Vec3& from, const math::Vec3& to, const Picture& picture, std::vector<Line>& lines);

        SceneSelection& m_selection;
        const engine::Camera* m_camera{nullptr};
        std::optional<math::Mat4> m_draggedDecal;
        Shape m_shape;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_VOLUME_OUTLINE_HPP

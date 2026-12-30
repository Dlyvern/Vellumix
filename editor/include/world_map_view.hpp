#ifndef VLX_EDITOR_WORLD_MAP_VIEW_HPP
#define VLX_EDITOR_WORLD_MAP_VIEW_HPP

#include "history/history.hpp"
#include "scene_document.hpp"
#include "world_map.hpp"
#include "world_shapes.hpp"

#include "engine/asset_store.hpp"
#include "engine/camera.hpp"
#include "engine/cell_place.hpp"
#include "engine/model_loader.hpp"
#include "engine/world_cells.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/widget.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace vlx::editor
{
    class WorldMapView : public ui::Widget
    {
    public:
        WorldMapView(SceneDocument& document, const engine::AssetStore& assets, const engine::ModelLoader& models, const history::History& history);

        void setCamera(const engine::Camera* camera);
        void showAll();
        void update();

        std::function<void(math::Vec2 world)> onVisited;

    private:
        using Clock = std::chrono::steady_clock;

        struct Content
        {
            uint64_t scene{0};
            uint64_t history{0};
            uint64_t cells{0};
            bool isLoading{false};

            bool operator==(const Content&) const = default;
        };

        ui::Button& addButton(ui::Widget& bar, std::string text, std::string tooltip, std::function<void()> onClicked);
        Content findContent() const;
        void updateShapes(const Content& content);
        void showPicture();
        void showCells();
        void showButtons();
        void showText();
        std::string describe(const std::vector<engine::CellStatus>& cells) const;
        std::vector<engine::CellPlace> getSelected() const;

        static std::string countCells(size_t count);

        SceneDocument& m_document;
        const engine::ModelLoader& m_models;
        const history::History& m_history;
        const engine::Camera* m_camera{nullptr};

        WorldShapes m_shapes;
        std::optional<Content> m_shownShapes;
        std::optional<Content> m_shownCells;
        Clock::time_point m_lastShapes;
        bool m_showsProblems{true};

        ui::Button* m_load{nullptr};
        ui::Button* m_unload{nullptr};
        ui::Button* m_loadAll{nullptr};
        ui::Label* m_text{nullptr};
        WorldMap* m_map{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_WORLD_MAP_VIEW_HPP

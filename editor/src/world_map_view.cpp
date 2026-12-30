#include "world_map_view.hpp"

#include "format_bytes.hpp"
#include "world_picture.hpp"

#include "engine/map_tile.hpp"

#include <algorithm>
#include <format>
#include <iterator>
#include <set>
#include <unordered_set>
#include <utility>

namespace vlx::editor
{
    using engine::CellPlace;
    using engine::CellState;
    using engine::CellStatus;

    WorldMapView::WorldMapView(SceneDocument& document, const engine::AssetStore& assets, const engine::ModelLoader& models, const history::History& history) : m_document(document), m_models(models), m_history(history), m_shapes(assets)
    {
        constexpr float k_gap = 6.0f;

        setLayout({ui::Direction::Column, k_gap, math::Vec2(k_gap)});

        auto& bar = add<ui::Widget>();
        bar.setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});

        m_load = &addButton(bar, "Load", "Load the selected cells", [this]
        {
            m_showsProblems = true;
            m_document.loadCells(getSelected(), m_camera ? m_camera->getPosition() : math::Vec3(0.0f));
        });

        m_unload = &addButton(bar, "Unload", "Take the selected cells out of memory.\nCells with unsaved changes stay loaded, save the scene first.", [this]
        {
            m_showsProblems = true;
            m_document.unloadCells(getSelected());
        });

        m_loadAll = &addButton(bar, "Load All", "Load every cell of the world", [this] { m_document.loadAllCells(); });
        addButton(bar, "Show All", "Show the whole world on the map", [this] { showAll(); });

        m_text = &bar.add<ui::Label>("");
        m_text->setElide(ui::Elide::End);
        m_text->setStretch(1.0f);
        m_text->setTooltip("The world from above, bright = high, dark = not loaded.\nDrag over the map = select cells, Ctrl adds to the selection.\nDouble click = go there and load the cells around it.\nWheel = zoom, middle mouse button = move the map.\nThe number of MB is the size of the meshes, each model counted once.");

        m_map = &add<WorldMap>();
        m_map->setStretch(1.0f);
        m_map->onSelectionChanged = [this]
        {
            m_showsProblems = false;
            m_shownCells.reset();
        };
        m_map->onVisited = [this](math::Vec2 world)
        {
            if(onVisited)
                onVisited(world);
        };
    }

    void WorldMapView::setCamera(const engine::Camera* camera)
    {
        m_camera = camera;
    }

    void WorldMapView::showAll()
    {
        m_map->showAll();
    }

    void WorldMapView::update()
    {
        const Content content = findContent();

        if(m_camera)
            m_map->setCamera(m_camera->getPosition(), m_camera->getForward());

        updateShapes(content);
        showButtons();

        if(content == m_shownCells)
            return;

        m_shownCells = content;
        showCells();
        showText();
    }

    ui::Button& WorldMapView::addButton(ui::Widget& bar, std::string text, std::string tooltip, std::function<void()> onClicked)
    {
        auto& button = bar.add<ui::Button>(std::move(text));
        button.setTooltip(std::move(tooltip));
        button.onClicked = std::move(onClicked);
        return button;
    }

    WorldMapView::Content WorldMapView::findContent() const
    {
        const engine::Scene* scene = m_document.getScene();
        return {scene ? scene->getRevision() : 0, m_history.getRevision(), m_document.getCells().getRevision(), m_models.isLoading()};
    }

    void WorldMapView::updateShapes(const Content& content)
    {
        constexpr std::chrono::milliseconds k_pause{500};
        constexpr std::chrono::milliseconds k_workTime{1};

        const Clock::time_point now = Clock::now();
        engine::Scene* scene = m_document.getScene();

        if(scene && content != m_shownShapes && !m_shapes.isBuilding() && !m_document.isLocked() && now - m_lastShapes >= k_pause)
        {
            const std::vector<CellStatus> cells = m_document.getCells().getCells();
            const auto loadedCount = static_cast<size_t>(std::ranges::count(cells, CellState::Loaded, &CellStatus::state));

            m_shownShapes = content;
            m_shapes.start(*scene, WorldPicture::findSide(std::max(loadedCount, m_shapes.getTiles().size())));
        }

        if(!m_shapes.update(now + k_workTime))
            return;

        m_lastShapes = now;
        showPicture();
    }

    void WorldMapView::showPicture()
    {
        MapTiles tiles = m_shapes.getTiles();
        const bool modelsAreLoading = m_models.isLoading();

        for(const CellStatus& cell : m_document.getCells().getCells())
        {
            const bool isMissing = cell.state != CellState::Loaded || (modelsAreLoading && !tiles.contains(cell.place));

            if(isMissing && !cell.info->heights.empty())
                tiles.insert_or_assign(cell.place, engine::MapTile::fromText(cell.place, cell.info->heights, cell.info->bounds));
        }

        const ui::Theme& theme = getTheme();
        m_map->setPicture(WorldPicture(tiles, theme.framePressed, theme.accent));
    }

    void WorldMapView::showCells()
    {
        WorldMap::Cells cells;

        for(const CellStatus& cell : m_document.getCells().getCells())
            cells.emplace_hint(cells.end(), cell.place, cell.state);

        m_map->setCells(std::move(cells));
    }

    void WorldMapView::showButtons()
    {
        const bool canChange = !m_document.isLocked();
        const bool hasSelected = canChange && !m_map->getSelected().empty();

        m_load->setEnabled(hasSelected);
        m_unload->setEnabled(hasSelected);
        m_loadAll->setEnabled(canChange && !m_document.getCells().isComplete());
    }

    void WorldMapView::showText()
    {
        const engine::WorldCells& cells = m_document.getCells();
        const std::vector<CellStatus> all = cells.getCells();
        const size_t refused = m_showsProblems ? cells.getRefused().size() : 0;
        const size_t damaged = m_showsProblems ? cells.getDamaged().size() : 0;
        const std::set<CellPlace>& selected = m_map->getSelected();

        m_text->setStyle(refused + damaged > 0 ? ui::TextStyle::Warning : ui::TextStyle::Dim);

        if(refused > 0)
        {
            m_text->setText(std::format("Unsaved changes in {}, save the scene first", countCells(refused)));
        }
        else if(damaged > 0)
        {
            m_text->setText(std::format("{} could not be loaded, the log says why", countCells(damaged)));
        }
        else if(all.empty())
        {
            m_text->setText("Save the scene to split it into cells");
        }
        else
        {
            std::vector<CellStatus> shown;
            std::ranges::copy_if(all, std::back_inserter(shown), [&](const CellStatus& cell) { return selected.empty() ? cell.state == CellState::Loaded : selected.contains(cell.place); });

            const std::string cellCount = selected.empty() ? std::format("{} of {} loaded", shown.size(), countCells(all.size())) : countCells(shown.size()) + " selected";
            m_text->setText(std::format("{}: {}", cellCount, describe(shown)));
        }
    }

    std::string WorldMapView::countCells(size_t count)
    {
        return std::format("{} {}", count, count == 1 ? "cell" : "cells");
    }

    std::string WorldMapView::describe(const std::vector<CellStatus>& cells) const
    {
        size_t objects = 0;
        uint64_t bytes = 0;
        std::unordered_set<engine::assets::AssetId> models;

        for(const CellStatus& cell : cells)
        {
            objects += cell.info->objectCount;
            models.insert(cell.info->models.begin(), cell.info->models.end());
        }

        for(const engine::assets::AssetId model : models)
            bytes += m_models.findMeshBytes(model);

        return std::format("{} objects, {}", objects, formatBytes(bytes));
    }

    std::vector<CellPlace> WorldMapView::getSelected() const
    {
        const std::set<CellPlace>& selected = m_map->getSelected();
        return {selected.begin(), selected.end()};
    }
} //namespace vlx::editor

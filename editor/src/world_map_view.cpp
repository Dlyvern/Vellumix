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

        addLoading();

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

    void WorldMapView::addLoading()
    {
        constexpr float k_gap = 8.0f;
        constexpr float k_fieldWidth = 90.0f;

        auto& row = add<ui::Widget>();
        row.setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});
        row.add<ui::Label>("Load distance").setStyle(ui::TextStyle::Dim);

        m_loadDistance = &row.add<ui::NumberField>();
        m_loadDistance->setRange(engine::WorldSettings::k_minDistance, engine::WorldSettings::k_maxDistance);
        m_loadDistance->setSpeed(1.0f);
        m_loadDistance->setDecimals(0);
        m_loadDistance->setSuffix(" m");
        m_loadDistance->setSize({k_fieldWidth, 0.0f});
        m_loadDistance->setTooltip("Play and the finished game load the cells around the camera up to this distance\nand take them out of memory behind it. Saved in the scene.\nPlayers can lower it with the setting World distance.");
        m_loadDistance->onChanged = [this](float value) { changeWorld([value](engine::WorldSettings& world) { world.loadDistance = value; }); };

        m_loadEverything = &row.add<ui::Checkbox>("Load everything");
        m_loadEverything->setTooltip("Play and the finished game load the whole world at the start and keep it.\nOnly for worlds that fit into the memory of every player.");
        m_loadEverything->onChanged = [this](bool checked) { changeWorld([checked](engine::WorldSettings& world) { world.loadEverything = checked; }); };

        m_farVersions = &row.add<ui::Checkbox>("Far versions");
        m_farVersions->setTooltip("Show simple versions of the cells that are not loaded.\nThey are made when the scene is opened or saved and can not be selected.\nPlay always shows them.");
        m_farVersions->onChanged = [this](bool checked) { m_document.setFarVersions(checked); };
    }

    void WorldMapView::changeWorld(const std::function<void(engine::WorldSettings&)>& change)
    {
        engine::Scene* scene = m_document.getScene();

        if(!scene || m_document.isLocked())
            return;

        engine::WorldSettings world = scene->getWorldSettings();
        change(world);
        scene->setWorldSettings(world);
    }

    void WorldMapView::setCamera(const engine::Camera* camera)
    {
        m_camera = camera;
    }

    void WorldMapView::setPlayedWorld(const engine::PlayedWorld* playedWorld)
    {
        m_playedWorld = playedWorld;
    }

    void WorldMapView::showAll()
    {
        m_map->showAll();
    }

    void WorldMapView::update()
    {
        Content content = findContent();

        if(m_camera)
            m_map->setCamera(m_camera->getPosition(), m_camera->getForward());

        updateShapes(content);
        showButtons();
        showLoading();

        if(m_playedWorld)
            content.playedCells = m_playedWorld->getRevision();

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
        return {scene ? scene->getRevision() : 0, m_history.getRevision(), m_document.getCells().getRevision(), m_models.isLoading() && !m_playedWorld, std::nullopt};
    }

    void WorldMapView::updateShapes(const Content& content)
    {
        constexpr std::chrono::milliseconds k_pause{500};
        constexpr std::chrono::milliseconds k_workTime{1};

        const Clock::time_point now = Clock::now();
        engine::Scene* scene = m_document.getScene();

        if(scene && content != m_shownShapes && !m_shapes.isBuilding() && now - m_lastShapes >= k_pause)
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
        if(m_playedWorld)
        {
            m_map->setCells(m_playedWorld->getCells());
            return;
        }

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

    void WorldMapView::showLoading()
    {
        const engine::Scene* scene = m_document.getScene();
        const engine::WorldSettings world = scene ? scene->getWorldSettings() : engine::WorldSettings{};
        const bool canChange = scene && !m_document.isLocked();

        m_loadDistance->setValue(world.loadDistance);
        m_loadDistance->setEnabled(canChange && !world.loadEverything);
        m_loadEverything->setChecked(world.loadEverything);
        m_loadEverything->setEnabled(canChange);
        m_farVersions->setChecked(m_document.showsFarVersions());
        m_farVersions->setEnabled(!m_document.isLocked());
    }

    void WorldMapView::showText()
    {
        if(m_playedWorld)
        {
            const WorldMap::Cells played = m_playedWorld->getCells();
            const auto loadedCount = std::ranges::count(played, CellState::Loaded, &WorldMap::Cells::value_type::second);

            m_text->setStyle(ui::TextStyle::Dim);
            m_text->setText(std::format("Playing: {} of {} loaded", loadedCount, countCells(played.size())));
            return;
        }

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

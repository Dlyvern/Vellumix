#include "scene_document.hpp"

#include "default_scene.hpp"

#include "engine/far_world.hpp"
#include "engine/map_tile.hpp"
#include "engine/scene_file.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/platform/diagnostics.hpp"

#include <algorithm>
#include <cstdint>
#include <format>
#include <limits>
#include <map>
#include <ranges>
#include <string_view>
#include <system_error>
#include <utility>

namespace vlx::editor
{
    namespace
    {
        std::string cleanName(std::string_view text)
        {
            while(!text.empty() && text.front() == ' ')
                text.remove_prefix(1);

            while(!text.empty() && text.back() == ' ')
                text.remove_suffix(1);

            if(text.ends_with(engine::k_sceneExtension))
                text.remove_suffix(engine::k_sceneExtension.size());

            return std::string(text);
        }

        bool isValidName(std::string_view name)
        {
            if(name.empty() || name.back() == '.' || name.back() == ' ')
                return false;

            return std::none_of(name.begin(), name.end(), [](char c)
            {
                return static_cast<unsigned char>(c) < 32 || std::string_view("\\/:*?\"<>|").find(c) != std::string_view::npos;
            });
        }
    } //namespace

    static engine::SceneMeshes makeMeshes(engine::ModelLoader& models)
    {
        return {
            .loadPrimitive = [&models](engine::Primitive primitive) { return models.loadPrimitive(primitive); },
            .loadModels = [&models](std::span<const engine::assets::AssetId> ids) { models.loadInBackground(ids); },
            .cancelLoading = [&models] { models.cancelLoading(); },
            .loadFor = [&models](std::span<const engine::Entity> entities) { models.loadFor(entities); },
            .isLoadingFor = [&models](engine::Entity entity) { return models.isLoadingFor(entity); },
            .farWorld = &models.getFarWorld()
        };
    }

    SceneDocument::SceneDocument(const engine::AssetStore& assets, engine::ModelLoader& models, engine::assets::AssetDatabase& database, engine::FileStreamer& streamer, core::ThreadPool& threadPool, std::filesystem::path areasFile) : m_models(models), m_database(database), m_cells(streamer, assets, database, makeMeshes(models)), m_farVersions(threadPool), m_areas(std::move(areasFile))
    {

    }

    void SceneDocument::setProject(project::Project* project)
    {
        m_project = project;
    }

    void SceneDocument::setScene(engine::Scene* scene)
    {
        m_scene = scene;
        setPath({});
        m_cells.setScene(scene);
    }

    void SceneDocument::setCamera(const engine::Camera* camera)
    {
        m_camera = camera;
    }

    engine::Scene* SceneDocument::getScene() const
    {
        return m_scene;
    }

    const engine::WorldCells& SceneDocument::getCells() const
    {
        return m_cells;
    }

    std::vector<engine::CellPlace> SceneDocument::findCells() const
    {
        return findCells(math::Vec3(0.0f), std::numeric_limits<float>::infinity());
    }

    std::vector<engine::CellPlace> SceneDocument::findCells(const math::Vec3& center, float radius) const
    {
        return findAround(m_cells.getCells(), center, radius);
    }

    float SceneDocument::findGround(math::Vec2 world) const
    {
        const std::optional<engine::CellPlace> place = engine::CellPlace::find({world.x, 0.0f, world.y});
        const std::vector<engine::CellStatus> cells = m_cells.getCells();
        const auto cell = place ? std::ranges::find(cells, *place, &engine::CellStatus::place) : cells.end();

        if(cell == cells.end())
            return 0.0f;

        const engine::MapTile tile = engine::MapTile::fromText(*place, cell->info->heights, cell->info->bounds);
        const auto last = static_cast<float>(tile.getSide()) - 1.0f;
        const math::Vec2 share = (world - place->getCorner()) / engine::CellPlace::k_size;
        const math::Vec2 pixel = glm::clamp(share * static_cast<float>(tile.getSide()), 0.0f, last);
        return tile.getHeight(static_cast<uint32_t>(pixel.x), static_cast<uint32_t>(pixel.y)).value_or(cell->info->bounds.min.y);
    }

    void SceneDocument::loadCells(std::span<const engine::CellPlace> places, const math::Vec3& viewer)
    {
        if(!m_locked)
            m_cells.load(places, viewer);
    }

    void SceneDocument::loadAllCells()
    {
        loadCells(findCells(), m_camera ? m_camera->getPosition() : math::Vec3(0.0f));
    }

    void SceneDocument::unloadCells(std::span<const engine::CellPlace> places)
    {
        if(!m_locked)
            m_cells.unload(places);
    }

    void SceneDocument::setFarVersions(bool shown)
    {
        m_showsFarVersions = shown;
        m_models.getFarWorld().setEnabled(m_locked || m_showsFarVersions);
    }

    bool SceneDocument::showsFarVersions() const
    {
        return m_showsFarVersions;
    }

    bool SceneDocument::isMakingFarVersions() const
    {
        return m_farVersions.isBusy() || (m_needsFarVersions && !m_locked);
    }

    const engine::FarWorld& SceneDocument::getFarWorld() const
    {
        return m_models.getFarWorld();
    }

    void SceneDocument::updateCells()
    {
        reloadFarVersions();

        if(m_locked)
            return;

        m_cells.update();
        updateFarVersions();
    }

    void SceneDocument::finishCells()
    {
        m_cells.finish();
    }

    bool SceneDocument::takeUnloaded()
    {
        return m_cells.takeUnloaded();
    }

    std::optional<WorldView> SceneDocument::takeStartView()
    {
        return std::exchange(m_startView, std::nullopt);
    }

    void SceneDocument::setLocked(bool locked)
    {
        m_locked = locked;
        setFarVersions(m_showsFarVersions);
    }

    void SceneDocument::openDefaultScene()
    {
        if(!m_scene)
            return;

        newScene();

        if(!m_project || m_project->defaultScene.empty())
            return;

        const std::optional<engine::assets::AssetId> id = engine::assets::AssetId::fromString(m_project->defaultScene);
        const std::optional<std::filesystem::path> path = id ? m_database.findPath(*id) : std::nullopt;

        if(path)
        {
            openScene(*path);
            return;
        }

        VLX_WARN("The default scene {} is missing", m_project->defaultScene);
        showMessage("The default scene of this project is missing, so a new scene was opened.");
    }

    void SceneDocument::openNewScene()
    {
        if(!m_scene)
            return;

        m_action = Action::New;
        runPendingAction();
    }

    void SceneDocument::requestNew()
    {
        if(m_scene && !m_locked && !isDialogOpen())
            request(Action::New);
    }

    void SceneDocument::requestOpen(const std::filesystem::path& path)
    {
        if(canSave() && !m_locked && !isDialogOpen())
            request(Action::Open, path);
    }

    void SceneDocument::requestSave()
    {
        if(canSave() && !isDialogOpen())
            saveChanges();
    }

    void SceneDocument::requestSaveAs()
    {
        if(canSave() && !isDialogOpen())
            askName();
    }

    void SceneDocument::requestQuit()
    {
        request(Action::Quit);
    }

    void SceneDocument::requestRestart()
    {
        request(Action::Restart);
    }

    SceneDocument::Dialog SceneDocument::getDialog() const
    {
        return m_dialog;
    }

    const std::string& SceneDocument::getMessage() const
    {
        return m_message;
    }

    SceneDocument::NameState SceneDocument::checkName(std::string_view name) const
    {
        const std::string clean = cleanName(name);

        if(clean.empty())
            return NameState::Empty;

        if(!m_project || !isValidName(clean))
            return NameState::Invalid;

        std::error_code error;
        return std::filesystem::exists(getScenePath(clean), error) ? NameState::Taken : NameState::Free;
    }

    void SceneDocument::saveAs(std::string_view name)
    {
        const std::string clean = cleanName(name);

        if(canSave() && isValidName(clean))
            saveAndContinue(getScenePath(clean));
    }

    void SceneDocument::saveChanges()
    {
        if(m_path.empty())
            askName();
        else
            saveAndContinue(m_path);
    }

    void SceneDocument::discardChanges()
    {
        runPendingAction();
    }

    void SceneDocument::closeDialog()
    {
        m_action = Action::None;
        m_dialog = Dialog::None;
    }

    std::vector<SceneDocument::File> SceneDocument::findScenes()
    {
        return findFiles([](const std::filesystem::path& path) { return path.extension() == engine::k_sceneExtension; });
    }

    bool SceneDocument::isDefaultScene(engine::assets::AssetId id) const
    {
        return m_project && id.toString() == m_project->defaultScene;
    }

    bool SceneDocument::isDefaultScene() const
    {
        const std::optional<engine::assets::AssetId> id = m_path.empty() ? std::nullopt : m_database.findId(m_path);
        return id && isDefaultScene(*id);
    }

    bool SceneDocument::canSave() const
    {
        return m_project && m_scene;
    }

    bool SceneDocument::isLocked() const
    {
        return m_locked;
    }

    bool SceneDocument::isDialogOpen() const
    {
        return m_dialog != Dialog::None;
    }

    bool SceneDocument::isModified() const
    {
        return m_cells.isModified();
    }

    bool SceneDocument::isQuitting() const
    {
        return m_quitting;
    }

    bool SceneDocument::isRestarting() const
    {
        return m_restarting;
    }

    bool SceneDocument::takeSceneReplaced()
    {
        return std::exchange(m_replaced, false);
    }

    std::optional<engine::assets::AssetId> SceneDocument::takeSavedScene()
    {
        return std::exchange(m_savedScene, std::nullopt);
    }

    std::string SceneDocument::getTitle() const
    {
        if(!m_project)
            return "Vellumix";

        return std::format("{} - {} - Vellumix", m_project->name, getSceneName());
    }

    const std::filesystem::path& SceneDocument::getPath() const
    {
        return m_path;
    }

    std::string SceneDocument::getSceneName() const
    {
        return m_path.empty() ? "Untitled" : core::toUtf8(m_path.stem());
    }

    void SceneDocument::request(Action action, const std::filesystem::path& path)
    {
        m_action = action;
        m_actionPath = path;

        if(hasChanges())
            m_dialog = Dialog::SaveChanges;
        else
            runPendingAction();
    }

    void SceneDocument::runPendingAction()
    {
        m_dialog = Dialog::None;

        switch(std::exchange(m_action, Action::None))
        {
            case Action::None: break;
            case Action::New: newScene(); break;
            case Action::Open: openScene(m_actionPath); break;
            case Action::Quit: quit(false); break;
            case Action::Restart: quit(true); break;
        }
    }

    void SceneDocument::newScene()
    {
        rememberArea();
        m_farVersions.cancel();
        m_needsFarVersions = false;
        m_models.cancelLoading();
        m_models.getFarWorld().close();
        m_scene->clear();
        createDefaultScene(*m_scene);
        m_cells.startNew();

        setPath({});
        m_startView.reset();
        m_replaced = true;
    }

    void SceneDocument::openScene(const std::filesystem::path& path)
    {
        std::optional<WorldView> view;
        rememberArea();

        if(!m_cells.open(path, [&](const engine::WorldStart& world) { return chooseCells(world, path, view); }))
        {
            showMessage(std::format("{} could not be opened. The log says why.", core::toUtf8(path.filename())));
            return;
        }

        setPath(path);
        openFarWorld();
        m_farVersions.cancel();
        m_needsFarVersions = true;
        m_startView = view;
        m_replaced = true;
    }

    void SceneDocument::quit(bool restarts)
    {
        rememberArea();
        m_quitting = true;
        m_restarting = restarts;
    }

    bool SceneDocument::isBig(std::span<const engine::CellStatus> cells)
    {
        constexpr float k_smallWorld = 1024.0f;

        if(cells.empty())
            return false;

        const auto [firstX, lastX] = std::ranges::minmax(cells | std::views::transform([](const engine::CellStatus& cell) { return cell.place.x; }));
        const auto [firstZ, lastZ] = std::ranges::minmax(cells | std::views::transform([](const engine::CellStatus& cell) { return cell.place.z; }));
        const int64_t length = std::max(int64_t{lastX} - firstX, int64_t{lastZ} - firstZ) + 1;
        return static_cast<float>(length) * engine::CellPlace::k_size > k_smallWorld;
    }

    WorldView SceneDocument::findView(const engine::WorldStart& world)
    {
        if(world.camera)
        {
            const math::Mat4& matrix = *world.camera;
            engine::Camera camera;
            camera.setRotation(math::toQuat(math::Mat3(math::normalize(math::Vec3(matrix[0])), math::normalize(math::Vec3(matrix[1])), math::normalize(math::Vec3(matrix[2])))));
            return {math::Vec3(matrix[3]), camera.getYaw(), camera.getPitch()};
        }

        constexpr float k_height = 2.0f;
        const engine::CellStatus& closest = findClosest(world.cells, math::Vec3(0.0f));
        const math::Vec2 middle = closest.place.getCorner() + engine::CellPlace::k_size * 0.5f;
        const engine::Camera usual;
        return {{middle.x, closest.info->bounds.max.y + k_height, middle.y}, usual.getYaw(), usual.getPitch()};
    }

    const engine::CellStatus& SceneDocument::findClosest(std::span<const engine::CellStatus> cells, const math::Vec3& position)
    {
        return *std::ranges::min_element(cells, {}, [&](const engine::CellStatus& cell) { return cell.place.getDistance(position); });
    }

    std::vector<engine::CellPlace> SceneDocument::findAround(std::span<const engine::CellStatus> cells, const math::Vec3& center, float radius)
    {
        std::vector<engine::CellPlace> places;

        for(const engine::CellStatus& cell : cells)
        {
            if(cell.place.getDistance(center) <= radius)
                places.push_back(cell.place);
        }

        return places;
    }

    std::vector<engine::CellPlace> SceneDocument::chooseCells(const engine::WorldStart& world, const std::filesystem::path& path, std::optional<WorldView>& view) const
    {
        if(!isBig(world.cells))
            return findAround(world.cells, math::Vec3(0.0f), std::numeric_limits<float>::infinity());

        const std::optional<engine::assets::AssetId> id = m_database.findId(path);

        if(const std::optional<RememberedArea> area = id ? m_areas.find(*id) : std::nullopt)
        {
            view = area->view;
            return area->cells;
        }

        view = findView(world);
        const std::vector<engine::CellPlace> places = findAround(world.cells, view->position, k_startRadius);
        return places.empty() ? std::vector{findClosest(world.cells, view->position).place} : places;
    }

    void SceneDocument::rememberArea() const
    {
        const std::optional<engine::assets::AssetId> id = m_path.empty() ? std::nullopt : m_database.findId(m_path);
        const std::vector<engine::CellStatus> cells = m_cells.getCells();

        if(!id || !m_camera || !isBig(cells))
            return;

        RememberedArea area{{}, {m_camera->getPosition(), m_camera->getYaw(), m_camera->getPitch()}};

        for(const engine::CellStatus& cell : cells)
        {
            if(cell.state == engine::CellState::Loaded || cell.state == engine::CellState::Loading)
                area.cells.push_back(cell.place);
        }

        m_areas.remember(*id, area);
    }

    void SceneDocument::openFarWorld()
    {
        const std::optional<engine::assets::AssetId> id = findSceneId();

        if(!id)
        {
            m_models.getFarWorld().close();
            return;
        }

        std::map<engine::CellPlace, engine::CellInfo> cells;

        for(const engine::CellStatus& cell : m_cells.getCells())
            cells.emplace(cell.place, *cell.info);

        m_models.getFarWorld().open(m_database.getCacheDirectory(), *id, cells);
    }

    void SceneDocument::reloadFarVersions()
    {
        for(const engine::CellPlace& place : m_farVersions.takeMade())
            m_models.getFarWorld().reload(place);
    }

    void SceneDocument::updateFarVersions()
    {
        if(!m_needsFarVersions || m_farVersions.isBusy() || m_cells.isBusy() || m_models.isLoading())
            return;

        m_needsFarVersions = false;
        const std::optional<engine::assets::AssetId> id = findSceneId();

        if(!id)
            return;

        engine::FarVersions::Job job{m_path, *id, m_database.getCacheDirectory(), {}};

        for(const engine::CellStatus& cell : m_cells.getCells())
            job.addModels(*cell.info, m_database);

        m_farVersions.start(std::move(job));
    }

    bool SceneDocument::save(const std::filesystem::path& path)
    {
        std::error_code error;
        std::filesystem::create_directories(path.parent_path(), error);

        std::filesystem::path target = path.lexically_normal();

        m_database.eachAsset([&](engine::assets::AssetId, const std::filesystem::path& existing)
        {
            std::error_code compareError;

            if(existing.extension() == engine::k_sceneExtension && std::filesystem::equivalent(existing, path, compareError))
                target = existing;
        });

        m_models.finishAdding();
        m_farVersions.cancel();
        m_needsFarVersions = true;

        if(!m_cells.save(target))
            return false;

        setPath(target);
        m_database.scan(m_project->getAssetsDirectory());
        m_savedScene = findSceneId();
        openFarWorld();
        rememberArea();

        if(m_project->defaultScene.empty())
            setDefaultScene();

        return true;
    }

    void SceneDocument::saveAndContinue(const std::filesystem::path& path)
    {
        if(!save(path))
            showMessage("The scene could not be saved. The log says why.");
        else if(m_dialog != Dialog::Message)
            runPendingAction();
    }

    void SceneDocument::askName()
    {
        m_dialog = Dialog::SaveAs;
    }

    void SceneDocument::showMessage(std::string message)
    {
        m_action = Action::None;
        m_message = std::move(message);
        m_dialog = Dialog::Message;
    }

    std::optional<engine::assets::AssetId> SceneDocument::findSceneId()
    {
        if(m_path.empty())
            return std::nullopt;

        if(const auto id = m_database.findId(m_path))
            return id;

        m_database.scan(m_project->getAssetsDirectory());
        return m_database.findId(m_path);
    }

    void SceneDocument::setDefaultScene()
    {
        const std::optional<engine::assets::AssetId> id = findSceneId();

        if(!id)
        {
            showMessage("This scene has no asset ID, so it can not be the default scene. The log says why.");
            return;
        }

        const std::string previous = std::exchange(m_project->defaultScene, id->toString());

        if(project::saveProject(*m_project))
            return;

        m_project->defaultScene = previous;
        showMessage("The project file could not be saved. The log says why.");
    }

    std::vector<SceneDocument::File> SceneDocument::findFiles(const std::function<bool(const std::filesystem::path&)>& accepts)
    {
        std::vector<File> files;

        if(!m_project)
            return files;

        const std::filesystem::path assets = m_project->getAssetsDirectory();

        if(!m_database.scan(assets))
            return files;

        m_database.eachAsset([&](engine::assets::AssetId id, const std::filesystem::path& path)
        {
            if(accepts(path))
                files.push_back({core::toUtf8(path.lexically_relative(assets).generic_u8string()), path, id});
        });

        std::sort(files.begin(), files.end(), [](const File& left, const File& right)
        {
            return left.label < right.label;
        });

        return files;
    }

    std::filesystem::path SceneDocument::getScenePath(const std::string& name) const
    {
        std::filesystem::path path = m_project->getAssetsDirectory() / "scenes" / core::fromUtf8(name);
        path += engine::k_sceneExtension;
        return path;
    }

    void SceneDocument::setPath(const std::filesystem::path& path)
    {
        m_path = path;

        const std::filesystem::path shown = m_project && !path.empty() ? path.lexically_proximate(m_project->getRoot()) : path;
        platform::Diagnostics::setLine("Scene", shown.empty() ? "not saved yet" : core::toUtf8(shown.generic_u8string()));
    }

    bool SceneDocument::hasChanges() const
    {
        return m_project && isModified();
    }
} //namespace vlx::editor

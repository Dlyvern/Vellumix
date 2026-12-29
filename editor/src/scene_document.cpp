#include "scene_document.hpp"

#include "default_scene.hpp"

#include "engine/scene_file.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/platform/diagnostics.hpp"

#include <algorithm>
#include <format>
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

    SceneDocument::SceneDocument(engine::AssetStore& assets, engine::ModelLoader& models, engine::assets::AssetDatabase& database) : m_assets(assets), m_models(models), m_database(database)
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
        rememberSaved();
    }

    void SceneDocument::setLocked(bool locked)
    {
        m_locked = locked;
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
        if(!m_scene)
            return false;

        const std::optional<std::string> text = engine::writeScene(*m_scene, m_assets, m_database);

        return !text || text != m_savedText;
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
            case Action::Quit: m_quitting = true; break;
            case Action::Restart: m_quitting = m_restarting = true; break;
        }
    }

    void SceneDocument::newScene()
    {
        m_models.cancelLoading();
        m_scene->clear();
        createDefaultScene(*m_scene);

        setPath({});
        m_replaced = true;
        rememberSaved();
    }

    void SceneDocument::openScene(const std::filesystem::path& path)
    {
        if(!engine::loadScene(path, *m_scene, m_models))
        {
            showMessage(std::format("{} could not be opened. The log says why.", core::toUtf8(path.filename())));
            return;
        }

        setPath(path);
        m_replaced = true;
        rememberSaved();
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

        if(!engine::saveScene(target, *m_scene, m_assets, m_database))
            return false;

        setPath(target);
        m_database.scan(m_project->getAssetsDirectory());
        rememberSaved();
        m_savedScene = findSceneId();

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

    void SceneDocument::rememberSaved()
    {
        m_savedText = m_scene ? engine::writeScene(*m_scene, m_assets, m_database) : std::nullopt;
    }

    bool SceneDocument::hasChanges() const
    {
        return m_project && isModified();
    }
} //namespace vlx::editor

#ifndef VLX_EDITOR_SCENE_DOCUMENT_HPP
#define VLX_EDITOR_SCENE_DOCUMENT_HPP

#include "remembered_areas.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/camera.hpp"
#include "engine/cell_place.hpp"
#include "engine/far_versions.hpp"
#include "engine/model_loader.hpp"
#include "engine/scene.hpp"
#include "engine/streaming/file_streamer.hpp"
#include "engine/world_cells.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/math/math.hpp"
#include "vellumix/project/project.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor
{
    class SceneDocument
    {
    public:
        enum class Dialog
        {
            None,
            SaveChanges,
            SaveAs,
            Message
        };

        enum class NameState
        {
            Empty,
            Invalid,
            Free,
            Taken
        };

        struct File
        {
            std::string label;
            std::filesystem::path path;
            engine::assets::AssetId id;
        };

        static constexpr float k_startRadius = 256.0f;

        SceneDocument(const engine::AssetStore& assets, engine::ModelLoader& models, engine::assets::AssetDatabase& database, engine::FileStreamer& streamer, core::ThreadPool& threadPool, std::filesystem::path areasFile);
        SceneDocument(const SceneDocument&) = delete;
        SceneDocument& operator=(const SceneDocument&) = delete;

        void setProject(project::Project* project);
        void setScene(engine::Scene* scene);
        void setCamera(const engine::Camera* camera);
        void setLocked(bool locked);

        engine::Scene* getScene() const;
        const engine::WorldCells& getCells() const;
        std::vector<engine::CellPlace> findCells() const;
        std::vector<engine::CellPlace> findCells(const math::Vec3& center, float radius) const;
        float findGround(math::Vec2 world) const;
        void loadCells(std::span<const engine::CellPlace> places, const math::Vec3& viewer);
        void loadAllCells();
        void unloadCells(std::span<const engine::CellPlace> places);
        void setFarVersions(bool shown);
        bool showsFarVersions() const;
        bool isMakingFarVersions() const;
        const engine::FarWorld& getFarWorld() const;
        void updateCells();
        void finishCells();
        bool takeUnloaded();
        std::optional<WorldView> takeStartView();

        void openDefaultScene();
        void openNewScene();
        void requestNew();
        void requestOpen(const std::filesystem::path& path);
        void requestSave();
        void requestSaveAs();
        void requestQuit();
        void requestRestart();
        void setDefaultScene();

        Dialog getDialog() const;
        const std::string& getMessage() const;
        NameState checkName(std::string_view name) const;
        void saveAs(std::string_view name);
        void saveChanges();
        void discardChanges();
        void closeDialog();

        std::vector<File> findScenes();
        bool isDefaultScene(engine::assets::AssetId id) const;
        bool isDefaultScene() const;

        bool canSave() const;
        bool isLocked() const;
        bool isDialogOpen() const;
        bool isModified() const;
        bool isQuitting() const;
        bool isRestarting() const;
        bool takeSceneReplaced();
        std::optional<engine::assets::AssetId> takeSavedScene();
        std::optional<engine::assets::AssetId> findSceneId();

        std::string getTitle() const;
        std::string getSceneName() const;
        const std::filesystem::path& getPath() const;

    private:
        enum class Action
        {
            None,
            New,
            Open,
            Quit,
            Restart
        };

        void request(Action action, const std::filesystem::path& path = {});
        void runPendingAction();
        void newScene();
        void openScene(const std::filesystem::path& path);
        void quit(bool restarts);
        bool save(const std::filesystem::path& path);
        void saveAndContinue(const std::filesystem::path& path);
        void askName();
        void showMessage(std::string message);

        std::vector<File> findFiles(const std::function<bool(const std::filesystem::path&)>& accepts);
        std::filesystem::path getScenePath(const std::string& name) const;
        void setPath(const std::filesystem::path& path);
        bool hasChanges() const;

        static bool isBig(std::span<const engine::CellStatus> cells);
        static WorldView findView(const engine::WorldStart& world);
        static const engine::CellStatus& findClosest(std::span<const engine::CellStatus> cells, const math::Vec3& position);
        static std::vector<engine::CellPlace> findAround(std::span<const engine::CellStatus> cells, const math::Vec3& center, float radius);
        std::vector<engine::CellPlace> chooseCells(const engine::WorldStart& world, const std::filesystem::path& path, std::optional<WorldView>& view) const;
        void rememberArea() const;
        void openFarWorld();
        void reloadFarVersions();
        void updateFarVersions();

        engine::ModelLoader& m_models;
        engine::assets::AssetDatabase& m_database;
        engine::WorldCells m_cells;
        engine::FarVersions m_farVersions;
        bool m_needsFarVersions{false};
        bool m_showsFarVersions{true};
        RememberedAreas m_areas;

        project::Project* m_project{nullptr};
        engine::Scene* m_scene{nullptr};
        const engine::Camera* m_camera{nullptr};

        std::filesystem::path m_path;
        std::optional<WorldView> m_startView;

        Action m_action{Action::None};
        std::filesystem::path m_actionPath;

        Dialog m_dialog{Dialog::None};
        std::string m_message;

        bool m_locked{false};
        bool m_replaced{false};
        std::optional<engine::assets::AssetId> m_savedScene;
        bool m_quitting{false};
        bool m_restarting{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SCENE_DOCUMENT_HPP

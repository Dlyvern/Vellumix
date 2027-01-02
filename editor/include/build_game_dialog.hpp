#ifndef VLX_EDITOR_BUILD_GAME_DIALOG_HPP
#define VLX_EDITOR_BUILD_GAME_DIALOG_HPP

#include "asset_pictures.hpp"
#include "game_build.hpp"
#include "icon_field.hpp"
#include "project_libraries.hpp"
#include "project_scripts.hpp"
#include "property_list.hpp"
#include "scene_document.hpp"
#include "shader/scene_shaders.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/game_packer.hpp"
#include "engine/saved_light.hpp"
#include "engine/script/script_registry.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/project/project.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/checkbox.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/progress_bar.hpp"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace vlx::editor
{
    class BuildGameDialog : public ui::Dialog
    {
    public:
        BuildGameDialog(core::ThreadPool& threadPool, engine::assets::AssetDatabase& database, AssetPictures& pictures, const SceneDocument& document, const SceneShaders& shaders, const engine::script::ScriptRegistry& registry);

        void setScripts(const ProjectScripts* scripts);

        void show(project::Project& project);
        void update();

    private:
        ui::Label& addText(PropertyList& list, std::string name);
        void addIcon(PropertyList& list, AssetPictures& pictures);
        void addSavedLight(PropertyList& list);
        void addMessages();
        void addProgress();

        void showStartScene(const project::Project& project);
        ProjectLibraries::Built showScripts();
        void showSavedLight();
        void showMessages(std::string note, ui::TextStyle style, std::string details = {}, std::string warning = {});
        void showExtras(const engine::PackContents& contents);
        void showCustomShaders(const engine::PackContents& contents);
        void showProgress(bool visible);
        void updateOpenFolder();

        void saveIcon(engine::assets::AssetId id);
        void build();
        void finish(const engine::GamePacker::Result& result);
        std::string describeProblem(const engine::GamePacker::Result& result) const;
        static std::string describeContents(const engine::PackContents& contents);
        static std::string describeLight(const engine::SavedLight& light);
        std::optional<GameProgram> findGameProgram();

        core::ThreadPool& m_threadPool;
        engine::assets::AssetDatabase& m_database;
        const SceneDocument& m_document;
        const SceneShaders& m_shaders;
        const engine::script::ScriptRegistry& m_registry;
        project::Project* m_project{nullptr};
        const ProjectScripts* m_projectScripts{nullptr};
        ProjectScripts::State m_shownState{ProjectScripts::State::None};
        std::unique_ptr<engine::GamePacker> m_packer;
        std::filesystem::path m_buildFolder;
        std::filesystem::path m_settingsFile;
        engine::assets::AssetId m_sceneId;
        std::string m_lightWarning;

        ui::Label* m_name{nullptr};
        IconField* m_icon{nullptr};
        ui::Label* m_startScene{nullptr};
        ui::Label* m_scripts{nullptr};
        ui::Label* m_folder{nullptr};
        ui::Checkbox* m_includesLight{nullptr};
        ui::Label* m_savedLight{nullptr};

        ui::Widget* m_messages{nullptr};
        ui::Label* m_note{nullptr};
        ui::Label* m_details{nullptr};
        ui::Label* m_extras{nullptr};
        ui::Label* m_customShaders{nullptr};
        ui::Label* m_warning{nullptr};
        ui::Widget* m_progressArea{nullptr};
        ui::Label* m_step{nullptr};
        ui::ProgressBar* m_progress{nullptr};

        ui::Button* m_close{nullptr};
        ui::Button* m_openFolder{nullptr};
        ui::Button* m_build{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_BUILD_GAME_DIALOG_HPP

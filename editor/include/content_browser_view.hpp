#ifndef VLX_EDITOR_CONTENT_BROWSER_VIEW_HPP
#define VLX_EDITOR_CONTENT_BROWSER_VIEW_HPP

#include "asset_folders.hpp"
#include "asset_pictures.hpp"
#include "path_bar.hpp"
#include "scene_document.hpp"
#include "shown_pictures.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/model_loader.hpp"

#include "vellumix/project/project.hpp"
#include "vellumix/ui/action.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/grid_view.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/menu.hpp"
#include "vellumix/ui/text_field.hpp"
#include "vellumix/ui/tree_view.hpp"
#include "vellumix/ui/widget.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace vlx::editor
{
    class ContentBrowserView : public ui::Widget
    {
    public:
        ContentBrowserView(engine::assets::AssetDatabase& database, const engine::ModelLoader& models, SceneDocument& document, AssetPictures& pictures);

        void setProject(const project::Project* project);
        void setNewScriptAction(ui::Action& action);
        void showItem(const std::filesystem::path& path);
        void showProgress(bool visible);
        void refresh();
        void update();

        std::function<void(const std::filesystem::path&)> onModelChosen;
        std::function<void(const std::filesystem::path&)> onMaterialChosen;
        std::function<void(const std::filesystem::path&)> onTextureChosen;
        std::function<void(const std::filesystem::path&)> onScriptChosen;
        std::function<void(const std::filesystem::path&)> onShowInFolderRequested;
        std::function<void(const std::filesystem::path&)> onNewMaterialRequested;
        std::function<void(const std::filesystem::path&)> onChildMaterialRequested;
        std::function<void(const std::filesystem::path&)> onImportRequested;
        std::function<void(const std::filesystem::path&)> onImportSettingsRequested;

    protected:
        bool onRightClick(math::Vec2 position) override;

    private:
        static constexpr float k_tileSize = 96.0f;

        static std::string getTooltip(const AssetFolders::Item& item);
        static uintmax_t getSizeOnDisk(const AssetFolders::Item& item);

        void addToolbar();
        void addFolders(ui::Widget& parent);
        void addTiles(ui::Widget& parent);
        ui::Button& addStep(ui::Widget& parent, ui::IconFunction icon, std::string tooltip);

        void cleanHistory();
        void showFolders();
        void addFolderItem(const std::string& key, ui::TreeItem* parent);
        void showItems();
        void showPictures();
        void showMarks();
        void showFooter();
        void showPath();

        void goTo(const std::string& key);
        void goThroughHistory(int step);
        void openFolder(const std::string& key);
        void activate(const AssetFolders::Item& item);
        void openMenu(const AssetFolders::Item& item, math::Vec2 position);
        void addScriptItems(const AssetFolders::Item& script);
        void openFolderMenu(math::Vec2 position);
        std::filesystem::path getCurrentFolder() const;
        std::string getEmptyText() const;

        engine::assets::AssetDatabase& m_database;
        const engine::ModelLoader& m_models;
        SceneDocument& m_document;
        AssetPictures& m_pictures;
        const project::Project* m_project{nullptr};
        ui::Action* m_newScript{nullptr};

        AssetFolders m_folders;
        std::optional<uint64_t> m_revision;
        std::vector<AssetFolders::Item> m_items;
        ShownPictures m_shownPictures;
        std::vector<std::string> m_folderKeys;
        std::unordered_map<std::string, ui::TreeItem*> m_folderItems;

        std::vector<std::string> m_history{std::string()};
        size_t m_historyIndex{0};
        std::string m_current;
        std::filesystem::path m_openScene;
        std::string m_defaultScene;
        bool m_showsProgress{false};

        ui::Label* m_placeholder{nullptr};
        ui::Widget* m_browser{nullptr};
        ui::Button* m_back{nullptr};
        ui::Button* m_forward{nullptr};
        ui::Button* m_up{nullptr};
        PathBar* m_path{nullptr};
        ui::Button* m_import{nullptr};
        ui::TextField* m_search{nullptr};
        ui::TreeView* m_tree{nullptr};
        ui::GridView* m_grid{nullptr};
        ui::Menu* m_menu{nullptr};
        ui::Widget* m_empty{nullptr};
        ui::Label* m_emptyText{nullptr};
        ui::Label* m_footer{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_CONTENT_BROWSER_VIEW_HPP

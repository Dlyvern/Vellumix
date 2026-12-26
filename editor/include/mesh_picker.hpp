#ifndef VLX_EDITOR_MESH_PICKER_HPP
#define VLX_EDITOR_MESH_PICKER_HPP

#include "engine/asset_store.hpp"

#include "vellumix/ui/popup.hpp"

#include <functional>
#include <string>
#include <vector>

namespace vlx::ui
{
    class TextField;
    class TreeItem;
    class TreeView;
} //namespace vlx::ui

namespace vlx::editor
{
    class MeshPicker : public ui::Popup
    {
    public:
        explicit MeshPicker(engine::AssetStore& assets);

        static std::string getName(const engine::Mesh* mesh);

        void setMesh(engine::MeshId mesh);

        std::function<void(engine::MeshId)> onPicked;

    protected:
        void onOpened() override;
        bool onKeyPress(const ui::KeyEvent& event) override;

    private:
        void addMesh(engine::MeshId id, std::string name);
        void pick(const ui::TreeItem& item);
        ui::TreeItem* findFirstMatch() const;

        engine::AssetStore& m_assets;
        engine::MeshId m_mesh;
        std::vector<engine::MeshId> m_meshes;
        ui::TextField* m_search{nullptr};
        ui::TreeView* m_list{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MESH_PICKER_HPP

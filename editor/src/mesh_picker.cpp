#include "mesh_picker.hpp"

#include "vellumix/core/text.hpp"
#include "vellumix/platform/input.hpp"
#include "vellumix/ui/key_event.hpp"
#include "vellumix/ui/text_field.hpp"
#include "vellumix/ui/tree_view.hpp"

#include <utility>

namespace vlx::editor
{
    MeshPicker::MeshPicker(engine::AssetStore& assets) : m_assets(assets)
    {
        constexpr float k_width = 280.0f;
        constexpr float k_listHeight = 280.0f;

        ui::Widget& content = getContent();
        content.setLayout({ui::Direction::Column, 4.0f});
        setMinWidth(k_width);

        m_search = &content.add<ui::TextField>();
        m_search->setPlaceholder("Search meshes...");
        m_search->onChanged = [this](const std::string& text)
        {
            m_list->setFilter([text](const ui::TreeItem& item) { return core::containsIgnoreCase(item.getText(), text); });
        };

        m_search->onSubmitted = [this](const std::string&)
        {
            if(const ui::TreeItem* item = findFirstMatch())
                pick(*item);

            close();
        };

        m_list = &content.add<ui::TreeView>();
        m_list->setSize({0.0f, k_listHeight});
        m_list->onActivated = [this](ui::TreeItem&) { close(); };
        m_list->onSelected = [this](const ui::TreeItem* item)
        {
            if(item)
                pick(*item);
        };
    }

    std::string MeshPicker::getName(const engine::Mesh* mesh)
    {
        if(!mesh)
            return "None";

        return mesh->name.empty() ? "(unnamed)" : mesh->name;
    }

    void MeshPicker::setMesh(engine::MeshId mesh)
    {
        m_mesh = mesh;
    }

    void MeshPicker::onOpened()
    {
        m_search->setText("");
        m_list->setFilter(nullptr);
        m_list->clear();
        m_meshes.clear();

        addMesh({}, getName(nullptr));
        m_assets.eachMesh([this](engine::MeshId id, const engine::Mesh& mesh) { addMesh(id, getName(&mesh)); });

        m_search->requestFocus();
    }

    bool MeshPicker::onKeyPress(const ui::KeyEvent& event)
    {
        if(event.key != platform::Key::Down || !m_search->isFocused())
            return Popup::onKeyPress(event);

        if(ui::TreeItem* item = findFirstMatch())
        {
            m_list->setSelected(item);
            m_list->requestFocus();
            pick(*item);
        }

        return true;
    }

    void MeshPicker::addMesh(engine::MeshId id, std::string name)
    {
        ui::TreeItem& item = m_list->addItem(std::move(name));
        item.setId(m_meshes.size());
        item.setDim(!id.valid());
        m_meshes.push_back(id);

        if(id == m_mesh)
            m_list->setSelected(&item);
    }

    void MeshPicker::pick(const ui::TreeItem& item)
    {
        m_mesh = m_meshes[item.getId()];

        if(onPicked)
            onPicked(m_mesh);
    }

    ui::TreeItem* MeshPicker::findFirstMatch() const
    {
        for(size_t i = 0; i < m_list->getItemCount(); ++i)
            if(ui::TreeItem& item = m_list->getItem(i); core::containsIgnoreCase(item.getText(), m_search->getText()))
                return &item;

        return nullptr;
    }
} //namespace vlx::editor

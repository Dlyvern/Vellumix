#include "list_picker.hpp"

#include "vellumix/core/text.hpp"
#include "vellumix/platform/input.hpp"
#include "vellumix/ui/key_event.hpp"
#include "vellumix/ui/text_field.hpp"
#include "vellumix/ui/tree_view.hpp"

#include <utility>

namespace vlx::editor
{
    ListPicker::ListPicker(std::string searchText, float width)
    {
        constexpr float k_listHeight = 280.0f;

        ui::Widget& content = getContent();
        content.setLayout({ui::Direction::Column, 4.0f});
        setMinWidth(width);

        m_search = &content.add<ui::TextField>();
        m_search->setPlaceholder(std::move(searchText));
        m_search->onChanged = [this](const std::string& text)
        {
            m_list->setFilter([text](const ui::TreeItem& item) { return core::containsIgnoreCase(item.getText(), text); });
        };

        m_search->onSubmitted = [this](const std::string&)
        {
            if(const ui::TreeItem* item = findFirstMatch())
                pick(item->getId());

            close();
        };

        m_list = &content.add<ui::TreeView>();
        m_list->setSize({0.0f, k_listHeight});
        m_list->onActivated = [this](ui::TreeItem&) { close(); };
        m_list->onSelected = [this](const ui::TreeItem* item)
        {
            if(item)
                pick(item->getId());
        };
    }

    ui::TreeItem& ListPicker::addItem(std::string text, bool isSelected)
    {
        const size_t index = m_list->getItemCount();

        ui::TreeItem& item = m_list->addItem(std::move(text));
        item.setId(index);

        if(isSelected)
            m_list->setSelected(&item);

        return item;
    }

    ui::TreeView& ListPicker::getList()
    {
        return *m_list;
    }

    void ListPicker::onOpened()
    {
        m_search->setText("");
        m_list->setFilter(nullptr);
        m_list->clear();

        fill();
        m_search->requestFocus();
    }

    bool ListPicker::onKeyPress(const ui::KeyEvent& event)
    {
        if(event.key != platform::Key::Down || !m_search->isFocused())
            return Popup::onKeyPress(event);

        if(ui::TreeItem* item = findFirstMatch())
        {
            m_list->setSelected(item);
            m_list->requestFocus();
            pick(item->getId());
        }

        return true;
    }

    ui::TreeItem* ListPicker::findFirstMatch() const
    {
        for(size_t i = 0; i < m_list->getItemCount(); ++i)
            if(ui::TreeItem& item = m_list->getItem(i); core::containsIgnoreCase(item.getText(), m_search->getText()))
                return &item;

        return nullptr;
    }
} //namespace vlx::editor

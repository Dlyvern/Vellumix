#ifndef VLX_EDITOR_SETTING_ROW_HPP
#define VLX_EDITOR_SETTING_ROW_HPP

#include "vellumix/ui/button.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/widget.hpp"

#include <functional>
#include <string>
#include <string_view>

namespace vlx::editor
{
    class SettingRow : public ui::Widget
    {
    public:
        SettingRow(std::string name, std::string description, std::string pageName, const ui::Font& font);

        SettingRow& setAdvanced();
        SettingRow& blockIf(std::function<std::string()> getObstacle);
        SettingRow& afterEdit(std::function<void()> action);

        void update();
        void reportEdit();
        void reset();
        void setPageShown(bool shown);

        ui::Widget& getContent();
        bool isAdvanced() const;
        bool isChanged() const;
        bool matches(std::string_view lowerCaseWords) const;

        std::function<void()> onUpdate;
        std::function<bool()> isDifferent;
        std::function<void()> onReset;
        std::function<void()> onEdited;

    protected:
        void onDraw(ui::Canvas& canvas) override;

    private:
        const ui::Font& m_font;
        std::string m_searchText;
        std::string m_obstacleText;
        std::function<std::string()> m_getObstacle;
        std::function<void()> m_afterEdit;
        ui::Label* m_page{nullptr};
        ui::Label* m_obstacle{nullptr};
        ui::Widget* m_content{nullptr};
        ui::Button* m_reset{nullptr};
        bool m_advanced{false};
        bool m_changed{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SETTING_ROW_HPP

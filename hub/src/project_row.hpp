#ifndef VLX_FOLIO_PROJECT_ROW_HPP
#define VLX_FOLIO_PROJECT_ROW_HPP

#include "project_list.hpp"

#include "vellumix/ui/button.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/panel.hpp"

#include <cstdint>
#include <functional>

namespace vlx::folio
{
    class ProjectRow : public ui::Panel
    {
    public:
        ProjectRow(const ProjectEntry& entry, const ui::Font& iconFont);

        void update(bool canOpen);

        std::function<void()> onOpen;
        std::function<void()> onRemove;

    private:
        int64_t m_lastOpened{0};
        ui::Label* m_time{nullptr};
        ui::Button* m_openButton{nullptr};
    };
} //namespace vlx::folio

#endif //VLX_FOLIO_PROJECT_ROW_HPP

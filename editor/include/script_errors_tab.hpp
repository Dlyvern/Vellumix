#ifndef VLX_EDITOR_SCRIPT_ERRORS_TAB_HPP
#define VLX_EDITOR_SCRIPT_ERRORS_TAB_HPP

#include "build_errors.hpp"

#include "vellumix/ui/dock_area.hpp"
#include "vellumix/ui/widget.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor
{
    class ScriptErrorsTab
    {
    public:
        ScriptErrorsTab(ui::DockArea& dock, ui::DockPanel& neighbour);
        ScriptErrorsTab(const ScriptErrorsTab&) = delete;
        ScriptErrorsTab& operator=(const ScriptErrorsTab&) = delete;

        void show(const std::vector<BuildError>& errors);
        void close();

        std::function<void(const BuildError&)> onErrorClicked;

    private:
        class Row;

        void addPanel();
        void addError(ui::Widget& list, const BuildError& error) const;
        static std::string breakLines(std::string_view text);

        ui::DockArea& m_dock;
        ui::DockPanel& m_neighbour;
        ui::DockPanel* m_panel{nullptr};
        ui::Widget* m_content{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SCRIPT_ERRORS_TAB_HPP

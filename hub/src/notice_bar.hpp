#ifndef VLX_FOLIO_NOTICE_BAR_HPP
#define VLX_FOLIO_NOTICE_BAR_HPP

#include "vellumix/ui/button.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/widget.hpp"

#include <functional>
#include <string>

namespace vlx::folio
{
    class NoticeBar : public ui::Widget
    {
    public:
        NoticeBar();

        void show(std::string title, std::string text = {}, std::string button = {});

        std::function<void()> onAccepted;
        std::function<void()> onClosed;

    protected:
        void onDraw(ui::Canvas& canvas) override;

    private:
        ui::Label* m_title{nullptr};
        ui::Label* m_text{nullptr};
        ui::Button* m_button{nullptr};
    };
} //namespace vlx::folio

#endif //VLX_FOLIO_NOTICE_BAR_HPP

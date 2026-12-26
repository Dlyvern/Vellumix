#ifndef VLX_UI_RENAME_FIELD_HPP
#define VLX_UI_RENAME_FIELD_HPP

#include "vellumix/ui/text_field.hpp"

#include <functional>
#include <optional>
#include <string>

namespace vlx::ui
{
    class RenameField : public TextField
    {
    public:
        static constexpr float k_padding = 4.0f;

        RenameField();

        void start(const std::string& text);
        std::optional<std::string> finish();

        std::function<void(bool)> onFinished;

    protected:
        bool onRightClick(math::Vec2 position) override;
        void onFocusLost() override;
        bool onKeyPress(const KeyEvent& event) override;

    private:
        std::string m_original;
    };
} //namespace vlx::ui

#endif //VLX_UI_RENAME_FIELD_HPP

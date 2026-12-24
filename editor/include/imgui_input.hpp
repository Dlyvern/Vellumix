#ifndef VLX_EDITOR_IMGUI_INPUT_HPP
#define VLX_EDITOR_IMGUI_INPUT_HPP

#include "vellumix/platform/window.hpp"

namespace vlx::editor
{
    class ImguiInput
    {
    public:
        void update(const platform::Window& window, float dt);

    private:
        bool m_focused{true};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_IMGUI_INPUT_HPP

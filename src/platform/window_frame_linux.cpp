#include "window_frame.hpp"

namespace vlx::platform
{
    std::unique_ptr<WindowFrame> WindowFrame::create(const NativeWindowHandle&, TitleBar&)
    {
        return nullptr;
    }

    void WindowFrame::setDark(const NativeWindowHandle&)
    {

    }
} //namespace vlx::platform

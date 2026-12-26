#ifndef VLX_PLATFORM_WINDOW_FRAME_HPP
#define VLX_PLATFORM_WINDOW_FRAME_HPP

#include "vellumix/platform/window.hpp"

#include "vellumix/math/math.hpp"

#include <functional>
#include <memory>

namespace vlx::platform
{
    struct TitleBar
    {
        std::function<TitleBarPart(math::Vec2 position)> findPart;
        TitleBarPart hovered{TitleBarPart::None};
        TitleBarPart pressed{TitleBarPart::None};
        bool wasPressed{false};
    };

    class WindowFrame
    {
    public:
        static std::unique_ptr<WindowFrame> create(const NativeWindowHandle& window, TitleBar& titleBar);
        static void setDark(const NativeWindowHandle& window);

        virtual ~WindowFrame() = default;
    };
} //namespace vlx::platform

#endif //VLX_PLATFORM_WINDOW_FRAME_HPP

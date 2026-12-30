#ifndef VLX_PLATFORM_WINDOW_HPP
#define VLX_PLATFORM_WINDOW_HPP

#include "vellumix/platform/input.hpp"

#include <functional>
#include <string>
#include <memory>
#include <cstdint>

namespace vlx::platform
{
    enum class TitleBarPart
    {
        None,
        Drag,
        Minimize,
        Maximize,
        Close
    };

    struct WindowDesc
    {
        std::string title{"Test"};
        uint32_t width{1280};
        uint32_t height{720};
        bool hiddenOnCreation{false};
        bool focusOnShow{true};
        bool resizable{true};
        bool scaleToMonitor{false};
        bool fullscreen{false};
        bool centered{false};
        bool customTitleBar{false};
        bool darkFrame{false};
    };

    struct NativeWindowHandle
    {
        void* hwnd{nullptr};
        void* hinstance{nullptr};
    };

    class Window
    {
    public:
        static std::unique_ptr<Window> create(const WindowDesc& desc);
        ~Window();
        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;

        void pollEvents();
        bool shouldClose() const;
        void cancelClose();
        void setTitle(const std::string& title);
        void framebufferSize(uint32_t& width, uint32_t& height) const;
        void windowSize(uint32_t& width, uint32_t& height) const;
        float getContentScale() const;
        NativeWindowHandle nativeHandle() const;
        void hide();
        void show();
        void minimize();
        void restore();
        bool isVisible() const;
        bool isFocused() const;
        bool isMinimized() const;
        bool isMaximized() const;
        bool isResizable() const;
        void waitEvents(double timeoutSeconds);

        bool hasCustomTitleBar() const;
        void setTitleBar(std::function<TitleBarPart(math::Vec2 position)> findPart);
        TitleBarPart getHoveredTitleBarPart() const;
        TitleBarPart getPressedTitleBarPart() const;
        bool wasTitleBarPressed() const;

        const Input& getInput() const;
        void setCursorMode(CursorMode mode);
        CursorMode getCursorMode() const;
        void setCursorShape(CursorShape shape);
        CursorShape getCursorShape() const;

    private:
        struct Impl;
        explicit Window(std::unique_ptr<Impl> impl);
        void installInputCallbacks();
        void updateGamepads();
        std::unique_ptr<Impl> m_impl;
    };
}

#endif //VLX_PLATFORM_WINDOW_HPP
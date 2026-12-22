#ifndef VLX_PLATFORM_WINDOW_HPP
#define VLX_PLATFORM_WINDOW_HPP

#include <string>
#include <memory>
#include <cstdint>

namespace vlx::platform
{
    struct WindowDesc
    {
        std::string title{"Test"};
        uint32_t width{1280};
        uint32_t height{720};
        bool hiddenOnCreation{false};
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
        void framebufferSize(uint32_t& width, uint32_t& height) const;
        NativeWindowHandle nativeHandle() const;
        void hide();
        void show();
        bool isFocused() const;
        bool isMinimized() const;
        void waitEvents(double timeoutSeconds);

    private:
        struct Impl;
        explicit Window(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };
}

#endif //VLX_PLATFORM_WINDOW_HPP
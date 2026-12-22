#include "vellumix/platform/window.hpp"

#include "vellumix/core/log.hpp"

#define GLFW_EXPOSE_NATIVE_WIN32
#include "GLFW/glfw3.h"
#include "GLFW/glfw3native.h"

namespace vlx::platform
{
    namespace
    {
        void glfwErrorCallback(int errorCode, const char* description)
        {
            VLX_ERROR("[WindowBackend] Code: {} Description {} ", errorCode,
            description);
        }
    }

    struct Window::Impl
    {
        GLFWwindow* window{nullptr};

        ~Impl()
        {
            if (window)
                glfwDestroyWindow(window);

            glfwTerminate();
        }
    };

    std::unique_ptr<Window> Window::create(const WindowDesc& desc)
    {
        glfwSetErrorCallback(&glfwErrorCallback);

        if (!glfwInit())
        {
            VLX_ERROR("Failed to initialise GLFW");
            return nullptr;
        }

        auto impl = std::make_unique<Impl>();

        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        glfwWindowHint(GLFW_VISIBLE, !desc.hiddenOnCreation);

        impl->window = glfwCreateWindow(desc.width, desc.height, desc.title.c_str(), nullptr, nullptr);

        if (!impl->window)
        {
            VLX_ERROR("Failed to create window");
            return nullptr;
        }

        return std::unique_ptr<Window>(new Window(std::move(impl)));
    }

    Window::~Window() = default;

    bool Window::isFocused() const
    {
        int isFocused = glfwGetWindowAttrib(m_impl->window, GLFW_FOCUSED);

        return isFocused == GLFW_TRUE;
    }

    bool Window::isMinimized() const
    {
        int isMinimized = glfwGetWindowAttrib(m_impl->window, GLFW_ICONIFIED);

        return isMinimized == GLFW_TRUE;
    }

    void Window::waitEvents(double timeoutSeconds)
    {
        glfwWaitEventsTimeout(timeoutSeconds);
    }
    
    void Window::pollEvents()
    {
        glfwPollEvents();
    }

    bool Window::shouldClose() const
    {
        return glfwWindowShouldClose(m_impl->window);
    }

    void Window::hide()
    {
        glfwHideWindow(m_impl->window);
    }

    void Window::show()
    {
        glfwShowWindow(m_impl->window);
    }

    void Window::framebufferSize(uint32_t& width, uint32_t& height) const
    {
        int w{0}, h{0};
        glfwGetFramebufferSize(m_impl->window, &w, &h);

        width = w;
        height = h;
    }

    NativeWindowHandle Window::nativeHandle() const
    {
        return NativeWindowHandle{
            .hwnd = glfwGetWin32Window(m_impl->window),
            .hinstance = GetModuleHandle(nullptr)
        };
    }

    Window::Window(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {
        
    }
} //namespace vlx::platform
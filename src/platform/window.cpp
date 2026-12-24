#include "vellumix/platform/window.hpp"

#include "vellumix/core/log.hpp"

#include "glfw_input.hpp"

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
        Input input;
        CursorMode cursorMode{CursorMode::Normal};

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
        glfwWindowHint(GLFW_FOCUS_ON_SHOW, desc.focusOnShow);

        impl->window = glfwCreateWindow(desc.width, desc.height, desc.title.c_str(), nullptr, nullptr);

        if (!impl->window)
        {
            VLX_ERROR("Failed to create window");
            return nullptr;
        }

        auto window = std::unique_ptr<Window>(new Window(std::move(impl)));
        window->installInputCallbacks();

        return window;
    }

    void Window::installInputCallbacks()
    {
        GLFWwindow* handle = m_impl->window;

        glfwSetWindowUserPointer(handle, m_impl.get());

        glfwSetKeyCallback(handle, [](GLFWwindow* w, int key, int, int action, int)
        {
            if(action == GLFW_REPEAT)
                return;

            auto* impl = static_cast<Impl*>(glfwGetWindowUserPointer(w));
            impl->input.onKey(fromGlfwKey(key), action == GLFW_PRESS);
        });

        glfwSetMouseButtonCallback(handle, [](GLFWwindow* w, int button, int action, int)
        {
            auto* impl = static_cast<Impl*>(glfwGetWindowUserPointer(w));
            impl->input.onMouseButton(fromGlfwMouseButton(button), action == GLFW_PRESS);
        });

        glfwSetCursorPosCallback(handle, [](GLFWwindow* w, double x, double y)
        {
            auto* impl = static_cast<Impl*>(glfwGetWindowUserPointer(w));
            impl->input.onMouseMoved({static_cast<float>(x), static_cast<float>(y)});
        });

        glfwSetScrollCallback(handle, [](GLFWwindow* w, double, double y)
        {
            auto* impl = static_cast<Impl*>(glfwGetWindowUserPointer(w));
            impl->input.onScroll(static_cast<float>(y));
        });

        glfwSetCharCallback(handle, [](GLFWwindow* w, unsigned int codepoint)
        {
            auto* impl = static_cast<Impl*>(glfwGetWindowUserPointer(w));
            impl->input.onText(static_cast<char32_t>(codepoint));
        });

        double x{0.0}, y{0.0};
        glfwGetCursorPos(handle, &x, &y);
        m_impl->input.onMouseMoved({static_cast<float>(x), static_cast<float>(y)});
    }

    void Window::updateGamepads()
    {
        Input& input = m_impl->input;

        for(uint32_t i = 0; i < Input::k_maxGamepads; ++i)
        {
            const int jid = GLFW_JOYSTICK_1 + static_cast<int>(i);

            GLFWgamepadstate state;

            if(!glfwJoystickIsGamepad(jid) || !glfwGetGamepadState(jid, &state))
            {
                if(input.isGamepadConnected(i))
                {
                    VLX_INFO("Gamepad {} disconnected", i);
                    input.setGamepadDisconnected(i);
                }

                continue;
            }

            std::array<bool, static_cast<size_t>(GamepadButton::Count)> buttons{};

            for(size_t b = 0; b < buttons.size(); ++b)
                buttons[b] = state.buttons[toGlfwGamepadButton(static_cast<GamepadButton>(b))] == GLFW_PRESS;

            std::array<float, static_cast<size_t>(GamepadAxis::Count)> axes{};

            for(size_t a = 0; a < axes.size(); ++a)
                axes[a] = state.axes[toGlfwGamepadAxis(static_cast<GamepadAxis>(a))];

            axes[static_cast<size_t>(GamepadAxis::LeftY)] *= -1.0f;
            axes[static_cast<size_t>(GamepadAxis::RightY)] *= -1.0f;

            float& leftTrigger = axes[static_cast<size_t>(GamepadAxis::LeftTrigger)];
            float& rightTrigger = axes[static_cast<size_t>(GamepadAxis::RightTrigger)];
            leftTrigger = (leftTrigger + 1.0f) * 0.5f;
            rightTrigger = (rightTrigger + 1.0f) * 0.5f;

            const char* name = glfwGetGamepadName(jid);

            if(!input.isGamepadConnected(i))
                VLX_INFO("Gamepad {} connected: {}", i, name ? name : "Unknown");

            input.setGamepad(i, name ? name : "", buttons, axes);
        }
    }

    const Input& Window::getInput() const
    {
        return m_impl->input;
    }

    void Window::setCursorMode(CursorMode mode)
    {
        if(mode == m_impl->cursorMode)
            return;

        GLFWwindow* handle = m_impl->window;

        const bool locked = mode == CursorMode::Locked;

        if(glfwRawMouseMotionSupported())
            glfwSetInputMode(handle, GLFW_RAW_MOUSE_MOTION, locked ? GLFW_TRUE : GLFW_FALSE);

        switch(mode)
        {
            case CursorMode::Normal: glfwSetInputMode(handle, GLFW_CURSOR, GLFW_CURSOR_NORMAL); break;
            case CursorMode::Hidden: glfwSetInputMode(handle, GLFW_CURSOR, GLFW_CURSOR_HIDDEN); break;
            case CursorMode::Locked: glfwSetInputMode(handle, GLFW_CURSOR, GLFW_CURSOR_DISABLED); break;
        }

        m_impl->cursorMode = mode;
        m_impl->input.skipNextMouseDelta();
    }

    CursorMode Window::getCursorMode() const
    {
        return m_impl->cursorMode;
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
        m_impl->input.beginFrame();
        glfwWaitEventsTimeout(timeoutSeconds);
        updateGamepads();
    }

    void Window::pollEvents()
    {
        m_impl->input.beginFrame();
        glfwPollEvents();
        updateGamepads();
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

    void Window::windowSize(uint32_t& width, uint32_t& height) const
    {
        int w{0}, h{0};
        glfwGetWindowSize(m_impl->window, &w, &h);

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
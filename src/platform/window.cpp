#include "vellumix/platform/window.hpp"

#include "vellumix/core/log.hpp"

#include "glfw_input.hpp"
#include "window_frame.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#define GLFW_EXPOSE_NATIVE_WIN32
#include "GLFW/glfw3.h"
#include "GLFW/glfw3native.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace vlx::platform
{
    namespace
    {
        void glfwErrorCallback(int errorCode, const char* description)
        {
            VLX_ERROR("[WindowBackend] Code: {} Description {} ", errorCode,
            description);
        }

        int toGlfwCursor(CursorShape shape)
        {
            switch(shape)
            {
                case CursorShape::Text: return GLFW_IBEAM_CURSOR;
                case CursorShape::Hand: return GLFW_POINTING_HAND_CURSOR;
                case CursorShape::ResizeHorizontal: return GLFW_RESIZE_EW_CURSOR;
                case CursorShape::ResizeVertical: return GLFW_RESIZE_NS_CURSOR;
                default: return GLFW_ARROW_CURSOR;
            }
        }
    }

    struct Window::Impl
    {
        GLFWwindow* window{nullptr};
        Input input;
        CursorMode cursorMode{CursorMode::Normal};
        CursorShape cursorShape{CursorShape::Arrow};
        std::array<GLFWcursor*, static_cast<size_t>(CursorShape::Count)> cursors{};
        TitleBar titleBar;
        std::unique_ptr<WindowFrame> frame;

        ~Impl()
        {
            frame.reset();

            if (window)
                glfwDestroyWindow(window);

            glfwTerminate();
        }

        void readMouse()
        {
            double x{0.0}, y{0.0};
            glfwGetCursorPos(window, &x, &y);
            input.onMouseMoved({static_cast<float>(x), static_cast<float>(y)});
            input.onMouseInside(glfwGetWindowAttrib(window, GLFW_HOVERED) == GLFW_TRUE);
        }

        void coverScreen()
        {
            GLFWmonitor* screen = glfwGetPrimaryMonitor();
            const GLFWvidmode* mode = screen ? glfwGetVideoMode(screen) : nullptr;

            if(!mode)
                return;

            int x{0}, y{0};
            glfwGetMonitorPos(screen, &x, &y);
            glfwSetWindowPos(window, x, y);
            glfwSetWindowSize(window, mode->width, mode->height);
        }

        void centerOnScreen(const WindowDesc& desc)
        {
            float scaleX{1.0f}, scaleY{1.0f};

            if(desc.scaleToMonitor)
                glfwGetWindowContentScale(window, &scaleX, &scaleY);

            const double wantedWidth = static_cast<double>(desc.width) * scaleX;
            const double wantedHeight = static_cast<double>(desc.height) * scaleY;

            int x{0}, y{0}, screenWidth{0}, screenHeight{0};
            glfwGetMonitorWorkarea(glfwGetPrimaryMonitor(), &x, &y, &screenWidth, &screenHeight);

            int left{0}, top{0}, right{0}, bottom{0};
            glfwGetWindowFrameSize(window, &left, &top, &right, &bottom);

            const int freeWidth = screenWidth - left - right;
            const int freeHeight = screenHeight - top - bottom;

            if(wantedWidth <= 0.0 || wantedHeight <= 0.0 || freeWidth <= 0 || freeHeight <= 0)
                return;

            const double scale = std::min({1.0, freeWidth / wantedWidth, freeHeight / wantedHeight});
            const int width = static_cast<int>(wantedWidth * scale);
            const int height = static_cast<int>(wantedHeight * scale);

            glfwSetWindowSize(window, width, height);
            glfwSetWindowPos(window, x + left + (freeWidth - width) / 2, y + top + (freeHeight - height) / 2);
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
        glfwWindowHint(GLFW_RESIZABLE, desc.resizable);
        glfwWindowHint(GLFW_SCALE_TO_MONITOR, desc.scaleToMonitor);
        glfwWindowHint(GLFW_DECORATED, !desc.fullscreen);

        impl->window = glfwCreateWindow(desc.width, desc.height, desc.title.c_str(), nullptr, nullptr);

        if (!impl->window)
        {
            VLX_ERROR("Failed to create window");
            return nullptr;
        }

        if(desc.fullscreen)
            impl->coverScreen();
        else if(desc.centered)
            impl->centerOnScreen(desc);

        auto window = std::unique_ptr<Window>(new Window(std::move(impl)));
        window->installInputCallbacks();

        if(desc.darkFrame)
            WindowFrame::setDark(window->nativeHandle());

        if(desc.customTitleBar)
            window->m_impl->frame = WindowFrame::create(window->nativeHandle(), window->m_impl->titleBar);

        return window;
    }

    void Window::installInputCallbacks()
    {
        GLFWwindow* handle = m_impl->window;

        glfwSetWindowUserPointer(handle, m_impl.get());

        glfwSetKeyCallback(handle, [](GLFWwindow* w, int key, int, int action, int)
        {
            auto* impl = static_cast<Impl*>(glfwGetWindowUserPointer(w));

            if(action == GLFW_REPEAT)
                impl->input.onKeyRepeated(fromGlfwKey(key));
            else
                impl->input.onKey(fromGlfwKey(key), action == GLFW_PRESS);
        });

        glfwSetCursorEnterCallback(handle, [](GLFWwindow* w, int entered)
        {
            auto* impl = static_cast<Impl*>(glfwGetWindowUserPointer(w));
            impl->input.onMouseInside(entered == GLFW_TRUE);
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

        m_impl->readMouse();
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

        if(locked)
            m_impl->input.onMouseInside(false);
        else
            m_impl->readMouse();
    }

    CursorMode Window::getCursorMode() const
    {
        return m_impl->cursorMode;
    }

    void Window::setCursorShape(CursorShape shape)
    {
        if(shape == m_impl->cursorShape || shape == CursorShape::Count)
            return;

        GLFWcursor*& cursor = m_impl->cursors[static_cast<size_t>(shape)];

        if(!cursor)
            cursor = glfwCreateStandardCursor(toGlfwCursor(shape));

        glfwSetCursor(m_impl->window, cursor);
        m_impl->cursorShape = shape;
    }

    CursorShape Window::getCursorShape() const
    {
        return m_impl->cursorShape;
    }

    Window::~Window() = default;

    bool Window::isVisible() const
    {
        return glfwGetWindowAttrib(m_impl->window, GLFW_VISIBLE) == GLFW_TRUE;
    }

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

    bool Window::isMaximized() const
    {
        return glfwGetWindowAttrib(m_impl->window, GLFW_MAXIMIZED) == GLFW_TRUE;
    }

    bool Window::isResizable() const
    {
        return glfwGetWindowAttrib(m_impl->window, GLFW_RESIZABLE) == GLFW_TRUE;
    }

    void Window::waitEvents(double timeoutSeconds)
    {
        m_impl->input.beginFrame();
        m_impl->titleBar.wasPressed = false;
        glfwWaitEventsTimeout(timeoutSeconds);
        updateGamepads();
    }

    void Window::pollEvents()
    {
        m_impl->input.beginFrame();
        m_impl->titleBar.wasPressed = false;
        glfwPollEvents();
        updateGamepads();
    }

    bool Window::hasCustomTitleBar() const
    {
        return m_impl->frame != nullptr;
    }

    void Window::setTitleBar(std::function<TitleBarPart(math::Vec2 position)> findPart)
    {
        m_impl->titleBar.findPart = std::move(findPart);
    }

    TitleBarPart Window::getHoveredTitleBarPart() const
    {
        return m_impl->titleBar.hovered;
    }

    TitleBarPart Window::getPressedTitleBarPart() const
    {
        return m_impl->titleBar.pressed;
    }

    bool Window::wasTitleBarPressed() const
    {
        return m_impl->titleBar.wasPressed;
    }

    bool Window::shouldClose() const
    {
        return glfwWindowShouldClose(m_impl->window);
    }

    void Window::cancelClose()
    {
        glfwSetWindowShouldClose(m_impl->window, GLFW_FALSE);
    }

    void Window::setTitle(const std::string& title)
    {
        glfwSetWindowTitle(m_impl->window, title.c_str());
    }

    void Window::minimize()
    {
        glfwIconifyWindow(m_impl->window);
    }

    void Window::restore()
    {
        glfwRestoreWindow(m_impl->window);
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

    float Window::getContentScale() const
    {
        float x{1.0f}, y{1.0f};
        glfwGetWindowContentScale(m_impl->window, &x, &y);

        return x;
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
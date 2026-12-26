#include "vellumix/platform/splash_window.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <dwmapi.h>

#include <cmath>
#include <cstddef>
#include <utility>

namespace vlx::platform
{
    class Win32SplashWindow final : public SplashWindow
    {
    public:
        explicit Win32SplashWindow(bool focusOnShow);
        ~Win32SplashWindow() override;

        bool open(const SplashWindowDesc& desc);

        float getContentScale() const override;
        uint32_t getPixelWidth() const override;
        uint32_t getPixelHeight() const override;

        void show(std::vector<uint32_t> pixels) override;
        void waitEvents(double timeoutSeconds) override;

    private:
        static constexpr const wchar_t* k_className = L"VellumixSplashWindow";

        static LRESULT CALLBACK onMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
        void paint() const;

        HWND m_window{nullptr};
        std::vector<uint32_t> m_pixels;
        uint32_t m_width{0};
        uint32_t m_height{0};
        float m_scale{1.0f};
        bool m_focusOnShow{true};
        bool m_visible{false};
    };

    Win32SplashWindow::Win32SplashWindow(bool focusOnShow) : m_focusOnShow(focusOnShow)
    {

    }

    Win32SplashWindow::~Win32SplashWindow()
    {
        if(m_window)
            DestroyWindow(m_window);

        UnregisterClassW(k_className, GetModuleHandleW(nullptr));
    }

    bool Win32SplashWindow::open(const SplashWindowDesc& desc)
    {
        const HINSTANCE instance = GetModuleHandleW(nullptr);

        WNDCLASSEXW windowClass{sizeof(WNDCLASSEXW)};
        windowClass.lpfnWndProc = &onMessage;
        windowClass.hInstance = instance;
        windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
        windowClass.lpszClassName = k_className;
        RegisterClassExW(&windowClass);

        MONITORINFO monitor{sizeof(MONITORINFO)};
        GetMonitorInfoW(MonitorFromWindow(static_cast<HWND>(desc.sameMonitorAs.hwnd), MONITOR_DEFAULTTOPRIMARY), &monitor);

        const RECT& area = monitor.rcWork;
        const int centerX = (area.left + area.right) / 2;
        const int centerY = (area.top + area.bottom) / 2;

        m_window = CreateWindowExW(WS_EX_APPWINDOW, k_className, core::fromUtf8(desc.title).c_str(), WS_POPUP, centerX, centerY, 0, 0, nullptr, nullptr, instance, nullptr);

        if(!m_window)
            return false;

        SetWindowLongPtrW(m_window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

        m_scale = static_cast<float>(GetDpiForWindow(m_window)) / USER_DEFAULT_SCREEN_DPI;
        m_width = static_cast<uint32_t>(std::lround(static_cast<float>(desc.width) * m_scale));
        m_height = static_cast<uint32_t>(std::lround(static_cast<float>(desc.height) * m_scale));

        const int width = static_cast<int>(m_width);
        const int height = static_cast<int>(m_height);
        SetWindowPos(m_window, nullptr, centerX - width / 2, centerY - height / 2, width, height, SWP_NOZORDER | SWP_NOACTIVATE);

        const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUND;
        DwmSetWindowAttribute(m_window, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
        return true;
    }

    float Win32SplashWindow::getContentScale() const
    {
        return m_scale;
    }

    uint32_t Win32SplashWindow::getPixelWidth() const
    {
        return m_width;
    }

    uint32_t Win32SplashWindow::getPixelHeight() const
    {
        return m_height;
    }

    void Win32SplashWindow::show(std::vector<uint32_t> pixels)
    {
        if(pixels.size() != size_t(m_width) * m_height)
        {
            VLX_ERROR("A {}x{} splash window cannot show {} pixels", m_width, m_height, pixels.size());
            return;
        }

        m_pixels = std::move(pixels);
        InvalidateRect(m_window, nullptr, FALSE);

        if(!std::exchange(m_visible, true))
        {
            SetWindowPos(m_window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);

            if(m_focusOnShow)
                SetForegroundWindow(m_window);
        }

        UpdateWindow(m_window);
    }

    void Win32SplashWindow::waitEvents(double timeoutSeconds)
    {
        MsgWaitForMultipleObjectsEx(0, nullptr, static_cast<DWORD>(timeoutSeconds * 1000.0), QS_ALLINPUT, MWMO_INPUTAVAILABLE);

        MSG message;

        while(PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
            DispatchMessageW(&message);
    }

    LRESULT CALLBACK Win32SplashWindow::onMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        const auto* splash = reinterpret_cast<const Win32SplashWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));

        switch(message)
        {
            case WM_PAINT:
                if(!splash)
                    break;

                splash->paint();
                return 0;

            case WM_ERASEBKGND:
                return 1;

            case WM_CLOSE:
                return 0;

            default:
                break;
        }

        return DefWindowProcW(window, message, wParam, lParam);
    }

    void Win32SplashWindow::paint() const
    {
        PAINTSTRUCT paint;
        const HDC context = BeginPaint(m_window, &paint);

        BITMAPINFO picture{};
        picture.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        picture.bmiHeader.biWidth = static_cast<LONG>(m_width);
        picture.bmiHeader.biHeight = -static_cast<LONG>(m_height);
        picture.bmiHeader.biPlanes = 1;
        picture.bmiHeader.biBitCount = 32;
        picture.bmiHeader.biCompression = BI_RGB;

        if(!m_pixels.empty())
            SetDIBitsToDevice(context, 0, 0, m_width, m_height, 0, 0, 0, m_height, m_pixels.data(), &picture, DIB_RGB_COLORS);

        EndPaint(m_window, &paint);
    }

    std::unique_ptr<SplashWindow> SplashWindow::create(const SplashWindowDesc& desc)
    {
        auto window = std::make_unique<Win32SplashWindow>(desc.focusOnShow);

        if(!window->open(desc))
        {
            VLX_WARN("The splash window could not be created, error {}", GetLastError());
            return nullptr;
        }

        return window;
    }
} //namespace vlx::platform

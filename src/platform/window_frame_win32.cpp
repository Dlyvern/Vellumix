#include "window_frame.hpp"

#include "vellumix/core/log.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>

#include <utility>

namespace vlx::platform
{
    namespace
    {
        constexpr UINT_PTR k_subclassId = 1;

        TitleBarPart toButton(WPARAM hit)
        {
            switch(hit)
            {
                case HTMINBUTTON: return TitleBarPart::Minimize;
                case HTMAXBUTTON: return TitleBarPart::Maximize;
                case HTCLOSE: return TitleBarPart::Close;
                default: return TitleBarPart::None;
            }
        }
    } //namespace

    class Win32WindowFrame final : public WindowFrame
    {
    public:
        Win32WindowFrame(HWND window, TitleBar& titleBar);
        ~Win32WindowFrame() override;
        Win32WindowFrame(const Win32WindowFrame&) = delete;
        Win32WindowFrame& operator=(const Win32WindowFrame&) = delete;

        bool install();

    private:
        static LRESULT CALLBACK onMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR frame);
        LRESULT handle(UINT message, WPARAM wParam, LPARAM lParam);

        LRESULT resizeContent(WPARAM wParam, LPARAM lParam);
        LRESULT hitTest(WPARAM wParam, LPARAM lParam);
        void leaveRoomForTaskbar(RECT& area) const;

        void setHovered(TitleBarPart button);
        void release(TitleBarPart button);
        void openSystemMenu(LPARAM position);

        bool isResizable() const;
        int getMetric(int index) const;

        HWND m_window{nullptr};
        TitleBar& m_titleBar;
    };

    Win32WindowFrame::Win32WindowFrame(HWND window, TitleBar& titleBar) : m_window(window), m_titleBar(titleBar)
    {

    }

    Win32WindowFrame::~Win32WindowFrame()
    {
        RemoveWindowSubclass(m_window, &onMessage, k_subclassId);
    }

    bool Win32WindowFrame::install()
    {
        RECT area{};
        POINT content{};
        GetWindowRect(m_window, &area);
        ClientToScreen(m_window, &content);

        if(!SetWindowSubclass(m_window, &onMessage, k_subclassId, reinterpret_cast<DWORD_PTR>(this)))
            return false;

        const LONG systemBarHeight = content.y - area.top;
        const LONG height = area.bottom - area.top - systemBarHeight;
        SetWindowPos(m_window, nullptr, 0, 0, area.right - area.left, height, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        return true;
    }

    LRESULT CALLBACK Win32WindowFrame::onMessage(HWND, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR frame)
    {
        return reinterpret_cast<Win32WindowFrame*>(frame)->handle(message, wParam, lParam);
    }

    LRESULT Win32WindowFrame::handle(UINT message, WPARAM wParam, LPARAM lParam)
    {
        const TitleBarPart button = toButton(wParam);

        switch(message)
        {
            case WM_NCCALCSIZE:
                return resizeContent(wParam, lParam);

            case WM_NCHITTEST:
                return hitTest(wParam, lParam);

            case WM_NCMOUSEMOVE:
                setHovered(button);
                break;

            case WM_NCMOUSELEAVE:
                setHovered(TitleBarPart::None);
                break;

            case WM_NCLBUTTONDOWN:
            case WM_NCLBUTTONDBLCLK:
                m_titleBar.wasPressed = true;

                if(button == TitleBarPart::None)
                    break;

                m_titleBar.pressed = button;
                return 0;

            case WM_NCLBUTTONUP:
                if(button == TitleBarPart::None)
                    break;

                release(button);
                return 0;

            case WM_NCRBUTTONDOWN:
                m_titleBar.wasPressed = true;

                if(wParam != HTCAPTION)
                    break;

                return 0;

            case WM_NCRBUTTONUP:
                if(wParam != HTCAPTION)
                    break;

                openSystemMenu(lParam);
                return 0;

            default:
                break;
        }

        return DefSubclassProc(m_window, message, wParam, lParam);
    }

    LRESULT Win32WindowFrame::resizeContent(WPARAM wParam, LPARAM lParam)
    {
        RECT& area = *reinterpret_cast<RECT*>(lParam);
        const RECT window = area;
        const LRESULT result = DefSubclassProc(m_window, WM_NCCALCSIZE, wParam, lParam);

        if(IsIconic(m_window))
            return result;

        area.top = window.top;

        if(IsZoomed(m_window))
        {
            area.top += getMetric(SM_CYSIZEFRAME) + getMetric(SM_CXPADDEDBORDER);
            leaveRoomForTaskbar(area);
        }

        return result;
    }

    LRESULT Win32WindowFrame::hitTest(WPARAM wParam, LPARAM lParam)
    {
        const LRESULT result = DefSubclassProc(m_window, WM_NCHITTEST, wParam, lParam);

        if(result != HTCLIENT || !m_titleBar.findPart)
            return result;

        POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(m_window, &point);

        const TitleBarPart part = m_titleBar.findPart({static_cast<float>(point.x), static_cast<float>(point.y)});

        switch(part)
        {
            case TitleBarPart::Minimize: return HTMINBUTTON;
            case TitleBarPart::Maximize: return HTMAXBUTTON;
            case TitleBarPart::Close: return HTCLOSE;
            default: break;
        }

        if(isResizable() && !IsZoomed(m_window) && point.y < getMetric(SM_CYSIZEFRAME))
            return HTTOP;

        return part == TitleBarPart::Drag ? HTCAPTION : HTCLIENT;
    }

    void Win32WindowFrame::leaveRoomForTaskbar(RECT& area) const
    {
        constexpr LONG k_gap = 2;

        MONITORINFO monitor{sizeof(MONITORINFO)};
        GetMonitorInfoW(MonitorFromRect(&area, MONITOR_DEFAULTTONEAREST), &monitor);

        const auto hidesTaskbar = [&monitor](UINT edge)
        {
            APPBARDATA data{sizeof(APPBARDATA)};
            data.uEdge = edge;
            data.rc = monitor.rcMonitor;
            return SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &data) != 0;
        };

        if(hidesTaskbar(ABE_LEFT))
            area.left += k_gap;

        if(hidesTaskbar(ABE_TOP))
            area.top += k_gap;

        if(hidesTaskbar(ABE_RIGHT))
            area.right -= k_gap;

        if(hidesTaskbar(ABE_BOTTOM))
            area.bottom -= k_gap;
    }

    void Win32WindowFrame::setHovered(TitleBarPart button)
    {
        if(button == m_titleBar.hovered)
            return;

        m_titleBar.hovered = button;
        m_titleBar.pressed = TitleBarPart::None;

        if(button == TitleBarPart::None)
            return;

        TRACKMOUSEEVENT tracking{sizeof(TRACKMOUSEEVENT)};
        tracking.dwFlags = TME_LEAVE | TME_NONCLIENT;
        tracking.hwndTrack = m_window;
        TrackMouseEvent(&tracking);
    }

    void Win32WindowFrame::release(TitleBarPart button)
    {
        if(std::exchange(m_titleBar.pressed, TitleBarPart::None) != button)
            return;

        WPARAM command = SC_CLOSE;

        if(button == TitleBarPart::Minimize)
            command = SC_MINIMIZE;
        else if(button == TitleBarPart::Maximize)
            command = IsZoomed(m_window) ? SC_RESTORE : SC_MAXIMIZE;

        if(button != TitleBarPart::Close)
            m_titleBar.hovered = TitleBarPart::None;

        PostMessageW(m_window, WM_SYSCOMMAND, command, 0);
    }

    void Win32WindowFrame::openSystemMenu(LPARAM position)
    {
        HMENU menu = GetSystemMenu(m_window, FALSE);
        const bool isMaximized = IsZoomed(m_window);

        const auto enable = [menu](UINT item, bool enabled)
        {
            EnableMenuItem(menu, item, MF_BYCOMMAND | (enabled ? MF_ENABLED : MF_GRAYED));
        };

        enable(SC_RESTORE, isMaximized);
        enable(SC_MOVE, !isMaximized);
        enable(SC_SIZE, !isMaximized && isResizable());
        enable(SC_MAXIMIZE, !isMaximized && isResizable());

        const int command = TrackPopupMenu(menu, TPM_RETURNCMD, GET_X_LPARAM(position), GET_Y_LPARAM(position), 0, m_window, nullptr);

        if(command != 0)
            PostMessageW(m_window, WM_SYSCOMMAND, static_cast<WPARAM>(command), 0);
    }

    bool Win32WindowFrame::isResizable() const
    {
        return (GetWindowLongPtrW(m_window, GWL_STYLE) & WS_THICKFRAME) != 0;
    }

    int Win32WindowFrame::getMetric(int index) const
    {
        return GetSystemMetricsForDpi(index, GetDpiForWindow(m_window));
    }

    std::unique_ptr<WindowFrame> WindowFrame::create(const NativeWindowHandle& window, TitleBar& titleBar)
    {
        auto frame = std::make_unique<Win32WindowFrame>(static_cast<HWND>(window.hwnd), titleBar);

        if(!frame->install())
        {
            VLX_WARN("The custom title bar could not be installed, the window keeps the one of the system");
            return nullptr;
        }

        return frame;
    }

    void WindowFrame::setDark(const NativeWindowHandle& window)
    {
        const BOOL dark = TRUE;
        DwmSetWindowAttribute(static_cast<HWND>(window.hwnd), DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    }
} //namespace vlx::platform

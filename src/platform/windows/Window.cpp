#include "platform/windows/Window.h"
#include "platform/windows/resource.h"
#include "ui/Localization.h"

#include <algorithm>
#include <hidusage.h>
#include <stdexcept>
#include <utility>

namespace {
    constexpr wchar_t kClassName[] = L"StahlhoelleStationWindow";
    constexpr DWORD kStyle = WS_OVERLAPPEDWINDOW;
    constexpr LONG kMinTrackSize = 160;            // keeps the swapchain from degenerating
    constexpr LPARAM kKeyRepeat = LPARAM{1} << 30; // WM_KEYDOWN: the key was already down

    bool frameSizeForClient(RECT client, UINT dpi, SIZE &size) {
        if (!AdjustWindowRectExForDpi(&client, kStyle, FALSE, 0, dpi))
            return false;

        size = {
            .cx = client.right - client.left, 
            .cy = client.bottom - client.top
        };

        return true;
    }
}

Window::Window(std::wstring_view title, int width, int height, bool hidden, bool startFullscreen)
    : instance_{GetModuleHandleW(nullptr)} {
    const WNDCLASSEXW windowClass{
        .cbSize = sizeof(WNDCLASSEXW),
        .lpfnWndProc = windowProc,
        .hInstance = instance_,
        .hIcon = LoadIconW(instance_, MAKEINTRESOURCEW(IDI_STAHLHOELLE)),
        .hCursor = LoadCursorW(nullptr, IDC_ARROW),
        .hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)), // not white while the game loads
        .lpszClassName = kClassName,
    };

    if (!RegisterClassExW(&windowClass))
        throw std::runtime_error("RegisterClassExW failed");

    // The destructor does not run if the constructor throws.
    try {
        const std::wstring caption{title};
        // A hidden capture has no window frame. A decorated window can lose part of
        // the requested image height when Windows clamps it to the monitor.
        if (hidden)
            CreateWindowExW(0, kClassName, caption.c_str(), WS_POPUP, 0, 0, width, height, nullptr, nullptr, instance_, this);
        else
            CreateWindowExW(0, kClassName, caption.c_str(), kStyle, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                            CW_USEDEFAULT, nullptr, nullptr, instance_, this);

        if (!hwnd_)
            throw std::runtime_error("CreateWindowExW failed");

        if (!hidden) {
            // Windows has now picked the startup monitor. Only the non-client frame scales with its DPI.
            SIZE frame{};
            if (!frameSizeForClient({0, 0, width, height}, GetDpiForWindow(hwnd_), frame) ||
                !SetWindowPos(hwnd_, nullptr, 0, 0, frame.cx, frame.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE))
                throw std::runtime_error("Could not set the initial client size");
        }

        const RAWINPUTDEVICE mouse {
            .usUsagePage = HID_USAGE_PAGE_GENERIC,
            .usUsage = HID_USAGE_GENERIC_MOUSE,
            .dwFlags = 0,
            .hwndTarget = hwnd_
        };

        if (!RegisterRawInputDevices(&mouse, 1, sizeof(mouse)))
            throw std::runtime_error("Raw mouse input unavailable");
    } catch (...) {
        destroy();
        throw;
    }

    if (!hidden) {
        if (startFullscreen)
            setFullscreen(true);
        captureOnFocus_ = true;
        ShowWindow(hwnd_, SW_SHOW);
        captureMouseIfFocused();
    }
}

Window::~Window() {
    destroy();
}

void Window::destroy() noexcept {
    grabMouse(false);

    if (hwnd_)
        DestroyWindow(hwnd_);

    UnregisterClassW(kClassName, instance_);
}

bool Window::processMessages() {
    MSG message;

    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        if (message.message == WM_QUIT)
            open_ = false;

        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    if (open_) {
        if (captureOnFocus_)
            captureMouseIfFocused();
        if (grabbed_) {
            if (GetForegroundWindow() == hwnd_ && !IsIconic(hwnd_))
                cursorClipped_ = lockCursorToCenter() || cursorClipped_;
            else {
                captureOnFocus_ = true;
                grabMouse(false);
            }
        }
    }

    return open_;
}

void Window::waitForMessages() {
    WaitMessage();
}

Input Window::takeInput() {
    return std::exchange(input_, {});
}

UINT Window::width() const {
    RECT rect{};
    GetClientRect(hwnd_, &rect);
    return static_cast<UINT>(rect.right - rect.left);
}

UINT Window::height() const {
    RECT rect{};
    GetClientRect(hwnd_, &rect);
    return static_cast<UINT>(rect.bottom - rect.top);
}

bool Window::confirmRestart(Language language) {
    const auto question = translate("RESTART AND OVERWRITE SAVED PROGRESS?", language);
    const bool captured = grabbed_;
    grabMouse(false);
    const int choice = MessageBoxW(hwnd_, widen(question).c_str(), L"Stahlhölle", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION);

    if (captured && GetForegroundWindow() == hwnd_)
        grabMouse(true);

    return choice == IDYES;
}

void Window::setTitle(const std::wstring &title) const {
    SetWindowTextW(hwnd_, title.c_str());
}

LRESULT CALLBACK Window::windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        auto *self = static_cast<Window *>(reinterpret_cast<const CREATESTRUCTW *>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }

    Window *self = reinterpret_cast<Window *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    if (!self)
        return DefWindowProcW(hwnd, message, wParam, lParam);

    const LRESULT result = self->handleMessage(message, wParam, lParam);

    if (message == WM_NCDESTROY) { // the last message: the handle is gone
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->hwnd_ = nullptr;
    }

    return result;
}

void Window::setFullscreen(bool on) {
    if (on == fullscreen_)
        return;

    fullscreen_ = on;
    const LONG_PTR shown = GetWindowLongPtrW(hwnd_, GWL_STYLE) & WS_VISIBLE;

    if (on) {
        GetWindowPlacement(hwnd_, &windowed_);
        MONITORINFO monitor{.cbSize = sizeof(MONITORINFO)};
        GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor);
        const RECT &area = monitor.rcMonitor;
        SetWindowLongPtrW(hwnd_, GWL_STYLE, WS_POPUP | shown);
        SetWindowPos(hwnd_, HWND_TOP, area.left, area.top, area.right - area.left, area.bottom - area.top, SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
    } else {
        SetWindowLongPtrW(hwnd_, GWL_STYLE, kStyle | shown);
        SetWindowPlacement(hwnd_, &windowed_);
        SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
    }

    // The mouse is confined to the client area, which has just changed.
    if (std::exchange(grabbed_, false))
        grabMouse(true);
}

void Window::captureMouseIfFocused() {
    if (GetForegroundWindow() == hwnd_ && IsWindowVisible(hwnd_) && !IsIconic(hwnd_)) {
        grabMouse(true);
        captureOnFocus_ = !grabbed_;
    }
}

void Window::centerCursor() const {
    if (!hwnd_ || IsIconic(hwnd_))
        return;
    RECT r{};
    if (!GetClientRect(hwnd_, &r) || r.right <= 0 || r.bottom <= 0)
        return;
    POINT center{r.right / 2, r.bottom / 2};
    ClientToScreen(hwnd_, &center);
    POINT cur{};
    if (!GetCursorPos(&cur) || cur.x != center.x || cur.y != center.y)
        SetCursorPos(center.x, center.y);
}

bool Window::lockCursorToCenter() {
    if (!hwnd_ || IsIconic(hwnd_))
        return false;
    RECT r{};
    if (!GetClientRect(hwnd_, &r) || r.right <= 0 || r.bottom <= 0)
        return false;
    POINT center{r.right / 2, r.bottom / 2};
    ClientToScreen(hwnd_, &center);
    // Clip to a tiny box around the window centre so the OS cursor can never reach screen edges,
    // the auto-hide taskbar, window borders, titlebar buttons, or adjacent monitors.
    const RECT lock{center.x - 1, center.y - 1, center.x + 2, center.y + 2};
    const bool clipped = ClipCursor(&lock) != FALSE;
    POINT cur{};
    if (!GetCursorPos(&cur) || cur.x != center.x || cur.y != center.y)
        SetCursorPos(center.x, center.y);
    return clipped;
}

void Window::grabMouse(bool on) {
    if (on == grabbed_)
        return;

    if (on) {
        if (!hwnd_ || GetForegroundWindow() != hwnd_ || IsIconic(hwnd_))
            return;

        cursorClipped_ = lockCursorToCenter();

        // A desktop can allow relative input while restricting system-wide cursor clipping.
        if (!cursorClipped_) {
            SetCapture(hwnd_);
            if (GetCapture() != hwnd_)
                return;
        }

        grabbed_ = true;
        SetCursor(nullptr);
    } else {
        const bool wasGrabbed = std::exchange(grabbed_, false);

        if (std::exchange(cursorClipped_, false))
            ClipCursor(nullptr);

        if (GetCapture() == hwnd_)
            ReleaseCapture();

        if (wasGrabbed && open_ && hwnd_ && GetForegroundWindow() == hwnd_ && !IsIconic(hwnd_))
            centerCursor();

        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
    }
}

void Window::onKeyDown(WPARAM key) {
    if ((key >= 'A' && key <= 'Z') || key == VK_SPACE || key == VK_SHIFT || key == VK_TAB)
        input_.press(static_cast<int>(key));
    switch (key) {
    case VK_F6:
        input_.quickSave = true;
        break;
    case VK_F9:
        input_.quickLoad = true;
        break;
    case VK_ESCAPE:
        // Gives the mouse back and opens the menu, or leaves a page of it.
        captureOnFocus_ = false;
        grabMouse(false);
        input_.back = true;
        break;
    case VK_RETURN:
        input_.accept = true;
        break;
    case VK_UP:
        input_.step = -1;
        break;
    case VK_DOWN:
        input_.step = 1;
        break;
    case VK_LEFT:
        input_.adjust = -1;
        break;
    case VK_RIGHT:
        input_.adjust = 1;
        break;
    case VK_SPACE:
        input_.jump = true;
        break;
    case '1':
    case '2':
    case '3':
    case '4':
    case '5':
    case '6':
    case '7':
    case '8':
        input_.weapon = static_cast<int>(key - '0');
        break;
    case 'E':
        input_.use = true;
        break;
    case 'Q':
        input_.quickSwap = true;
        break;
    case 'F':
        input_.focusPick = true;
        break;
    case 'M':
        input_.audio = true;
        break;
    case VK_F1:
        input_.help = true;
        break;
    case VK_F2:
        input_.path = true;
        break;
    case VK_F3:
        input_.hud = true;
        break;
    case VK_F4:
        input_.rate = true;
        break;
    case VK_F5:
        input_.photo = true;
        break;
    case VK_F11:
        setFullscreen(!fullscreen_);
        break;
    case VK_F12:
        input_.snapshot = true;
        break;
    case VK_OEM_PLUS:
    case VK_ADD:
    case VK_PRIOR:
        input_.zoom = -1;
        break;
    case VK_OEM_MINUS:
    case VK_SUBTRACT:
    case VK_NEXT:
        input_.zoom = 1;
        break;
    case 'R':
        input_.reset = true;
        break;
    default:
        break;
    }
}

void Window::paintProgress(HDC dc) const {
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int width = client.right, height = client.bottom;
    const auto fill = [&](RECT area, COLORREF colour) {
        const HBRUSH brush = CreateSolidBrush(colour);
        FillRect(dc, &area, brush);
        DeleteObject(brush);
    };
    fill(client, RGB(10, 9, 8));
    // The bar: a bronze frame a third of the window wide, filled from the left.
    const int barWidth = width / 3, barHeight = std::max(10, height / 60), left = (width - barWidth) / 2,
              top = height * 58 / 100;
    fill({left - 3, top - 3, left + barWidth + 3, top + barHeight + 3}, RGB(120, 60, 18));
    fill({left - 1, top - 1, left + barWidth + 1, top + barHeight + 1}, RGB(10, 9, 8));
    fill({left, top, left + static_cast<int>(float(barWidth) * std::clamp(loading_, 0.f, 1.f)), top + barHeight},RGB(255, 204, 107));

    SetBkMode(dc, TRANSPARENT);
    const auto write = [&](std::wstring_view text, int size, int y, COLORREF colour) {
        const HFONT font = CreateFontW(size, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
        const HGDIOBJ previous = SelectObject(dc, font);
        SetTextColor(dc, colour);

        RECT line {
            .left = 0, 
            .top = y, 
            .right = width, 
            .bottom = y + size * 2
        };

        DrawTextW(dc, text.data(), static_cast<int>(text.size()), &line, DT_CENTER | DT_TOP | DT_SINGLELINE);
        SelectObject(dc, previous);
        DeleteObject(font);
    };
    write(L"STAHLHÖLLE", height / 9, height * 36 / 100, RGB(255, 204, 107));
    write(loadingText_, std::max(14, height / 45), top + barHeight + height / 40, RGB(150, 112, 70));
}

void Window::showProgress(float fraction, std::wstring_view what) {
    loading_ = fraction;
    loadingText_ = what;

    if (const HDC dc = GetDC(hwnd_)) {
        paintProgress(dc);
        ReleaseDC(hwnd_, dc);
    }

    processMessages();
    input_ = {}; // keys pressed while loading are not meant for the game
}

LRESULT Window::handleMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_PAINT:
        // Until the game draws the window, Windows asks for the loading picture whenever it is uncovered.
        if (loading_ >= 0) {
            PAINTSTRUCT paint{};
            paintProgress(BeginPaint(hwnd_, &paint));
            EndPaint(hwnd_, &paint);
            return 0;
        }
        break;
    case WM_ERASEBKGND:
        if (loading_ < 0)
            return 1; // the game covers the whole window; erasing it would only flash
        break;
    case WM_CLOSE:
        open_ = false; // the owner tears everything down, then destroys the window
        return 0;
    case WM_KEYDOWN:
        if (!(lParam & kKeyRepeat) || wParam == VK_UP || wParam == VK_DOWN || wParam == VK_LEFT ||
            wParam == VK_RIGHT || wParam == VK_OEM_PLUS || wParam == VK_OEM_MINUS || wParam == VK_ADD ||
            wParam == VK_SUBTRACT || wParam == VK_PRIOR || wParam == VK_NEXT)
            onKeyDown(wParam);
        return 0;
    case WM_SYSKEYDOWN:
        if (wParam == VK_RETURN && !(lParam & kKeyRepeat)) { // Alt+Enter
            setFullscreen(!fullscreen_);
            return 0;
        }
        break;
    case WM_LBUTTONDOWN:
        if (grabbed_)
            input_.fire = true;
        else
            grabMouse(true);
        return 0;
    case WM_MOUSEWHEEL: {
        wheelRemainder_ += GET_WHEEL_DELTA_WPARAM(wParam);
        const int steps = wheelRemainder_ / WHEEL_DELTA;
        wheelRemainder_ %= WHEEL_DELTA;
        input_.wheel += steps;
        return 0;
    }
    case WM_SETFOCUS:
        if (captureOnFocus_)
            captureMouseIfFocused();
        break;
    case WM_CAPTURECHANGED:
        if (grabbed_ && !cursorClipped_ && reinterpret_cast<HWND>(lParam) != hwnd_)
            grabMouse(false);
        break;
    case WM_MOVE:
    case WM_SIZE:
    case WM_EXITSIZEMOVE:
        if (message == WM_SIZE && wParam == SIZE_MINIMIZED) {
            captureOnFocus_ = captureOnFocus_ || grabbed_;
            grabMouse(false);
        } else if (grabbed_ && GetForegroundWindow() == hwnd_) {
            cursorClipped_ = lockCursorToCenter();
        }
        break;
    case WM_KILLFOCUS:
    case WM_ENTERSIZEMOVE:
        if (message == WM_KILLFOCUS && grabbed_)
            captureOnFocus_ = true;
        grabMouse(false);
        wheelRemainder_ = 0;
        input_ = {};
        return 0;
    case WM_SETCURSOR:
        if (grabbed_) {
            SetCursor(nullptr);
            return TRUE;
        }
        break;
    case WM_INPUT: {
        // Relative mouse motion for mouse look. Larger packets come from other devices and are not read.
        RAWINPUT raw{};
        UINT size = sizeof(raw);
        if (grabbed_ && 
            GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) != static_cast<UINT>(-1) &&
            raw.header.dwType == RIM_TYPEMOUSE && !(raw.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE))
        {
            input_.dx += static_cast<float>(raw.data.mouse.lLastX);
            input_.dy += static_cast<float>(raw.data.mouse.lLastY);
        }

        break; // DefWindowProc releases the packet
    }
    case WM_GETDPISCALEDSIZE: {
        // Keep the client area, not the frame, at the same pixel size on a monitor with another DPI.
        RECT client{};
        if (!IsZoomed(hwnd_) && GetClientRect(hwnd_, &client) &&
            frameSizeForClient(client, static_cast<UINT>(wParam), *reinterpret_cast<SIZE *>(lParam)))
            return TRUE;
        break;
    }
    case WM_DPICHANGED: {
        const auto *suggested = reinterpret_cast<const RECT *>(lParam);
        SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                     suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO *>(lParam)->ptMinTrackSize = {kMinTrackSize, kMinTrackSize};
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd_, message, wParam, lParam);
}

std::wstring widen(std::string_view utf8) {
    if (utf8.empty())
        return {};

    const int size = static_cast<int>(utf8.size());
    std::wstring result(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, utf8.data(), size, nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), size, result.data(), static_cast<int>(result.size()));
    return result;
}

std::filesystem::path resourceDirectory() {
    std::wstring path(MAX_PATH, L'\0');

    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));

        if (length == 0)
            throw std::runtime_error("GetModuleFileNameW failed");

        if (length < path.size()) {
            path.resize(length);
            return std::filesystem::path{path}.parent_path();
        }

        path.resize(path.size() * 2); // truncated: retry with a larger buffer
    }
}

bool Window::keyHeld(int code) const {
    return GetForegroundWindow() == hwnd_ && (GetAsyncKeyState(code) & 0x8000) != 0;
}

void Window::warnSave(const char *message) const {
    MessageBoxW(hwnd_, widen(message).c_str(), L"Stahlhölle", MB_OK | MB_ICONWARNING);
}

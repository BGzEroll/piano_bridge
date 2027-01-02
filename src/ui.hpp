#pragma once
#include "audio.hpp"
#include "canvas.hpp"
#include <memory>

struct changes final : IMMNotificationClient {
    std::atomic<ULONG> refs{1};
    HWND window;
    explicit changes(HWND h) : window(h) {}
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override {
        auto n = --refs;
        if (!n)
            delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **p) override {
        if (id != __uuidof(IUnknown) && id != __uuidof(IMMNotificationClient)) {
            *p = nullptr;
            return E_NOINTERFACE;
        }
        *p = static_cast<IMMNotificationClient *>(this);
        AddRef();
        return S_OK;
    }
    HRESULT notify() {
        PostMessage(window, WM_APP + 2, 0, 0);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow f, ERole r, LPCWSTR) override {
        return f == eRender && r == eMultimedia ? notify() : S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return notify(); }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return notify(); }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return notify(); }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};

class window : canvas {
    static constexpr int width = 360, height = 152, left = 20, top = 92, field_width = width - 2 * left;
    static constexpr UINT_PTR device_timer = 1, retry_timer = 2;
    HWND win{}, menu{};
    canvas list;
    NOTIFYICONDATAW tray{};
    ComPtr<IMMDeviceEnumerator> monitor;
    ComPtr<changes> listener;
    std::unique_ptr<audio_engine> audio, retiring;
    vector<endpoint> inputs{{L"", L"关闭", false}};
    wstring selected_id, output, config_path, status;
    HRESULT audio_failure = S_OK;
    int selected = 0, hover = -1, cursor = 0, scroll = 0, retries = 0;
    bool exiting = false, tracking = false, focus = false, listening = false;

    void save() {
        if (auto f = _wfopen(config_path.c_str(), L"wb")) {
            fprintf(f, "capture=%s\n", utf8(selected_id).c_str());
            fclose(f);
        }
    }
    void load() {
        wchar_t path[MAX_PATH];
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        config_path = wstring(path).substr(0, wstring(path).find_last_of(L"\\/") + 1) + L"config.ini";
        auto f = _wfopen(config_path.c_str(), L"rb");
        if (!f)
            return;
        bool legacy = false;
        char line[4096];
        while (fgets(line, sizeof line, f)) {
            if (strncmp(line, "capture=", 8) == 0) {
                int n = strcspn(line + 8, "\r\n");
                selected_id.resize(n);
                selected_id.resize(MultiByteToWideChar(CP_UTF8, 0, line + 8, n, selected_id.data(), n));
            } else if (strncmp(line, "source=", 7) == 0)
                legacy = true;
        }
        fclose(f);
        if (legacy)
            save();
    }
    void repaint() {
        if (IsWindowVisible(win))
            InvalidateRect(win, nullptr, FALSE);
    }
    void appearance() {
        DWORD light = 1, size = sizeof(light);
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
        BOOL dark = !light;
        theme(dark);
        DwmSetWindowAttribute(win, 20, &dark, sizeof dark);
        if (menu)
            InvalidateRect(menu, nullptr, FALSE);
        repaint();
    }
    const wstring &label() const {
        static const wstring offline = L"设备已离线";
        return selected < 0 ? offline : inputs[selected].name;
    }
    wstring state(HRESULT hr) const {
        if (selected == 0)
            return L"已关闭";
        if (selected < 0)
            return L"等待设备连接";
        switch (hr) {
        case S_OK:
            return listening ? L"监听中" : L"连接中";
        case REGDB_E_CLASSNOTREG:
            return L"未装 ASIO4ALL";
        case asio::no_input:
            return L"音频输入不可用";
        case HRESULT_FROM_WIN32(ERROR_TIMEOUT):
            return L"ASIO 超时";
        case asio::reset_request:
            return L"驱动已重置";
        case HRESULT_FROM_WIN32(ERROR_NOT_FOUND):
            return L"无输出";
        case HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED):
            return L"输出非立体声";
        case E_ACCESSDENIED:
            return L"访问被拒";
        default:
            return audio ? L"输出不可用" : L"ASIO 启动失败";
        }
    }
    void update() {
        HRESULT hr = audio ? audio->stats.sink_error.load() : audio_failure;
        listening = audio && audio->stats.running && SUCCEEDED(hr);
        status = state(hr);
        wstring tip = L"PianoBridge · ";
        tip += listening ? L"正在监听 " + label() : selected == 0 ? L"音频已关闭" : status;
        if (tip != tray.szTip) {
            wcsncpy_s(tray.szTip, tip.c_str(), _TRUNCATE);
            Shell_NotifyIconW(NIM_MODIFY, &tray);
        }
        repaint();
    }
    void start_audio() {
        if (exiting || retiring || audio || selected <= 0 || FAILED(audio_failure))
            return;
        try {
            audio = std::make_unique<audio_engine>(win);
        } catch (HRESULT hr) {
            audio_failure = hr;
        }
    }
    void stop_audio() {
        KillTimer(win, retry_timer);
        retries = 0;
        audio_failure = S_OK;
        if (audio) {
            audio->request_stop();
            retiring = std::move(audio);
        }
    }
    void retry() {
        if (retries < 2)
            SetTimer(win, retry_timer, ++retries * 1000, nullptr);
    }
    void audio_changed() {
        // Wait for the previous host to release its endpoint before reopening.
        if (retiring && retiring->finished) {
            retiring.reset();
            if (exiting) {
                DestroyWindow(win);
                return;
            }
            start_audio();
        }
        if (audio && audio->finished) {
            audio_failure = audio->stats.error;
            audio.reset();
            // A USB endpoint may become active before the driver can open it.
            if (audio_failure == asio::no_input || audio_failure == asio::reset_request ||
                audio_failure == E_FAIL || audio_failure == HRESULT_FROM_WIN32(ERROR_TIMEOUT))
                retry();
        }
        update();
    }
    void refresh() {
        dismiss();
        KillTimer(win, device_timer);
        auto found = devices();
        std::erase_if(found, [](const endpoint &d) { return !piano_input(d); });
        found.insert(found.begin(), endpoint{L"", L"关闭", false});
        inputs = std::move(found);
        // A saved but absent endpoint (-1) is distinct from explicit off (0).
        auto it = std::find_if(inputs.begin(), inputs.end(), [&](auto &d) { return d.id == selected_id; });
        selected = it == inputs.end() ? -1 : int(it - inputs.begin());
        if (selected <= 0)
            stop_audio();
        else {
            auto dest = default_out();
            if (audio && (output != dest || audio->stats.sink_error == AUDCLNT_E_DEVICE_INVALIDATED))
                audio->switch_output();
            output = dest;
            start_audio();
        }
        update();
    }
    void choose(int i) {
        dismiss();
        if (selected != i || FAILED(audio_failure)) {
            stop_audio();
            selected_id = inputs[i].id;
            save();
            refresh();
        }
    }
    void draw() {
        box(20, 14, 28, 28, 7, ink);
        for (int i = 0; i < 3; i++)
            box(26 + i * 6, 20, 4, 16, 1, i == 2 ? ColorF(0x39c8ab) : bg);
        for (int i = 0; i < 2; i++)
            box(29 + i * 6, 19, 4, 10, 1, ink);
        text(L"PianoBridge", 58, 27, 192, 20, ink, true);
        if (hover > 0)
            box(hover == 1 ? 270 : 310, 10, 36, 36, 7, hot);
        line_to(282, 28, 294, 28, muted);
        line_to(323, 23, 333, 33, muted);
        line_to(333, 23, 323, 33, muted);
        box(left, 55, field_width, 1, 0, line);
        text(L"音频输入", left, 74, 108, 14, ink, true);
        auto tint = listening ? accent : selected == 0 ? muted : amber;
        dot(330 - text_width(status, 12), 74, 3, tint);
        text(status, 150, 74, 190, 12, tint, false, DWRITE_TEXT_ALIGNMENT_TRAILING);
        box(left, top, field_width, 40, 8, menu || focus ? accent : hover == 0 ? muted : line);
        box(left + 1, top + 1, field_width - 2, 38, 7, field);
        text(label(), 33, top + 20, 270, 14, selected == 0 ? muted : ink);
        int k = menu ? -1 : 1;
        line_to(312, top + 20 - 2 * k, 317, top + 20 + 3 * k, muted);
        line_to(317, top + 20 + 3 * k, 322, top + 20 - 2 * k, muted);
    }
    int rows() const { return std::min<int>(6, inputs.size()); }
    void draw_menu() {
        for (int j = 0; j < rows(); j++) {
            int i = scroll + j;
            float cy = 22 + j * 34;
            if (i == cursor)
                list.box(5, cy - 16, field_width - 10, 32, 6, hot);
            list.text(inputs[i].name, 13, cy, 270, 13, i == selected ? accent : ink, i == selected);
            if (i == selected) {
                list.line_to(290, cy, 294, cy + 4, accent, 1.8f);
                list.line_to(294, cy + 4, 302, cy - 5, accent, 1.8f);
            }
        }
        if (rows() < int(inputs.size()))
            list.box(field_width - 4, 5 + rows() * 34.f * scroll / inputs.size(), 2,
                     rows() * rows() * 34.f / inputs.size(), 1, muted);
    }
    void dismiss() {
        if (!menu)
            return;
        auto h = menu;
        menu = nullptr;
        list.reset();
        DestroyWindow(h);
        repaint();
    }
    void open() {
        refresh();
        cursor = std::max(selected, 0);
        scroll = std::clamp(cursor - 2, 0, int(inputs.size()) - rows());
        RECT r;
        GetWindowRect(win, &r);
        MONITORINFO screen{};
        screen.cbSize = sizeof screen;
        GetMonitorInfo(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST), &screen);
        auto px = [&](int n) { return int(lround(n * scale)); };
        int w = px(field_width), h = px(rows() * 34 + 10);
        auto &area = screen.rcWork;
        int x = std::clamp(r.left + px(left), area.left, area.right - w);
        int y = r.top + px(top + 46);
        if (y + h > area.bottom)
            y = r.top + px(top - 6) - h;
        list.scale = scale;
        menu = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"PianoBridge.List", nullptr, WS_POPUP, x,
                               y, w, h, win, nullptr, GetModuleHandle(nullptr), this);
        if (menu) {
            int corner = 2;
            DwmSetWindowAttribute(menu, 33, &corner, sizeof corner);
            SetWindowPos(menu, HWND_TOP, 0, 0, 0, 0,
                         SWP_SHOWWINDOW | SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
            repaint();
        }
    }
    static LRESULT CALLBACK list_handler(HWND h, UINT msg, WPARAM w, LPARAM l) {
        auto self = (window *)GetWindowLongPtrW(h, GWLP_USERDATA);
        if (msg == WM_NCCREATE) {
            self = (window *)((CREATESTRUCT *)l)->lpCreateParams;
            SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(self));
        }
        if (msg == WM_PAINT) {
            self->list.paint_window(h, self->field, [&] { self->draw_menu(); });
            return 0;
        }
        if (msg == WM_MOUSEACTIVATE)
            return MA_NOACTIVATE;
        if (msg == WM_MOUSEWHEEL)
            return SendMessage(self->win, msg, w, l);
        if (msg == WM_LBUTTONDOWN || msg == WM_MOUSEMOVE) {
            float y = GET_Y_LPARAM(l) / self->scale - 5;
            if (y >= 0 && y < self->rows() * 34) {
                int i = self->scroll + int(y / 34);
                if (msg == WM_LBUTTONDOWN)
                    SendMessageW(self->win, WM_COMMAND, i, (LPARAM)h);
                else if (i != self->cursor) {
                    self->cursor = i;
                    InvalidateRect(h, nullptr, FALSE);
                }
            }
            return 0;
        }
        return DefWindowProcW(h, msg, w, l);
    }
    int hit(float x, float y) {
        if (y < 55 && x >= 268)
            return x < 308 ? 1 : 2;
        return x >= left && x <= width - left && y >= top && y <= top + 40 ? 0 : -1;
    }
    void hide() {
        dismiss();
        ShowWindow(win, SW_HIDE);
        reset();
        hover = -1;
    }
    void restore() {
        if (exiting) {
            exiting = false;
            refresh();
        }
        SetWindowPos(win, HWND_TOP, 0, 0, 0, 0, SWP_SHOWWINDOW | SWP_NOSIZE | SWP_NOMOVE);
        SetForegroundWindow(win);
        repaint();
    }
    void tray_menu() {
        HMENU m = CreatePopupMenu();
        AppendMenu(m, MF_STRING, 1, L"打开");
        AppendMenu(m, MF_STRING, 2, L"退出");
        POINT pt;
        GetCursorPos(&pt);
        SetForegroundWindow(win);
        int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, win, nullptr);
        DestroyMenu(m);
        if (cmd == 1)
            restore();
        if (cmd == 2) {
            exiting = true;
            hide();
            stop_audio();
            if (!retiring)
                DestroyWindow(win);
        }
    }
    void size_for(UINT dpi, int x, int y) {
        scale = dpi / 96.f;
        dismiss();
        reset();
        SetWindowPos(win, nullptr, x, y, lround(width * scale), lround(height * scale),
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }
    static LRESULT CALLBACK handler(HWND h, UINT msg, WPARAM w, LPARAM l) {
        auto self = (window *)GetWindowLongPtrW(h, GWLP_USERDATA);
        if (msg == WM_NCCREATE) {
            self = (window *)((CREATESTRUCT *)l)->lpCreateParams;
            self->win = h;
            SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(self));
        }
        if (!self)
            return DefWindowProcW(h, msg, w, l);
        static UINT taskbar = RegisterWindowMessageW(L"TaskbarCreated");
        if (msg == taskbar) {
            Shell_NotifyIconW(NIM_ADD, &self->tray);
            return 0;
        }
        try {
            return self->handle(msg, w, l);
        } catch (HRESULT) {
            if (msg == WM_CREATE)
                return -1;
            self->retry();
            return 0;
        }
    }
    LRESULT handle(UINT msg, WPARAM w, LPARAM l) {
        switch (msg) {
        case WM_CREATE: {
            appearance();
            load();
            int corner = 2;
            DwmSetWindowAttribute(win, 33, &corner, sizeof corner);
            tray.cbSize = sizeof tray;
            tray.hWnd = win;
            tray.uID = 1;
            tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
            tray.hIcon = LoadIcon(GetModuleHandle(nullptr), MAKEINTRESOURCE(1));
            tray.uCallbackMessage = WM_APP + 1;
            wcscpy(tray.szTip, L"PianoBridge · 音频已关闭");
            Shell_NotifyIconW(NIM_ADD, &tray);
            monitor = enumerator();
            listener.Attach(new changes(win));
            check(monitor->RegisterEndpointNotificationCallback(listener.Get()));
            if (!selected_id.empty()) {
                selected = -1;
                PostMessageW(win, WM_APP + 2, 0, 0);
            }
            update();
            return 0;
        }
        case WM_SETTINGCHANGE:
        case WM_THEMECHANGED:
            appearance();
            return 0;
        case WM_DISPLAYCHANGE:
            dismiss();
            reset();
            repaint();
            return 0;
        case WM_DPICHANGED: {
            auto p = (RECT *)l;
            size_for(LOWORD(w), p->left, p->top);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            paint_window(win, bg, [&] { draw(); });
            return 0;
        case WM_APP + 3:
            audio_changed();
            return 0;
        case WM_APP + 2:
            if (!selected_id.empty() || menu)
                SetTimer(win, device_timer, 250, nullptr);
            return 0;
        case WM_TIMER:
            if (w != device_timer && w != retry_timer)
                break;
            KillTimer(win, w);
            if (w == retry_timer)
                audio_failure = S_OK;
            refresh();
            return 0;
        case WM_COMMAND:
            if (menu && HWND(l) == menu && w < inputs.size())
                choose(int(w));
            return 0;
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN: {
            int item = hit(GET_X_LPARAM(l) / scale, GET_Y_LPARAM(l) / scale);
            if (msg == WM_MOUSEMOVE) {
                if (!tracking) {
                    TRACKMOUSEEVENT data{sizeof data, TME_LEAVE, win, 0};
                    TrackMouseEvent(&data);
                    tracking = true;
                }
                if (item != hover) {
                    hover = item;
                    repaint();
                }
                SetCursor(LoadCursor(nullptr, item >= 0 ? IDC_HAND : IDC_ARROW));
                return 0;
            }
            focus = false;
            if (item > 0)
                hide();
            else if (menu)
                dismiss();
            else if (item == 0)
                open();
            else if (GET_Y_LPARAM(l) < 55 * scale)
                SendMessage(win, WM_NCLBUTTONDOWN, HTCAPTION, l);
            return 0;
        }
        case WM_MOUSELEAVE:
            hover = -1;
            tracking = false;
            repaint();
            return 0;
        case WM_MOUSEWHEEL:
            if (menu) {
                scroll = std::clamp(scroll + (GET_WHEEL_DELTA_WPARAM(w) < 0 ? 1 : -1), 0,
                                    int(inputs.size()) - rows());
                InvalidateRect(menu, nullptr, FALSE);
            }
            return 0;
        case WM_KILLFOCUS:
            focus = false;
            dismiss();
            repaint();
            return 0;
        case WM_KEYDOWN:
            if (w == VK_ESCAPE || w == VK_TAB) {
                dismiss();
                focus = w == VK_TAB;
                repaint();
            }
            if (w == VK_SPACE || w == VK_RETURN || w == VK_UP || w == VK_DOWN) {
                focus = true;
                if (!menu)
                    open();
                else if (w == VK_SPACE || w == VK_RETURN)
                    choose(cursor);
                else {
                    cursor = std::clamp(cursor + (w == VK_DOWN ? 1 : -1), 0, int(inputs.size()) - 1);
                    scroll = std::clamp(scroll, cursor - rows() + 1, cursor);
                    InvalidateRect(menu, nullptr, FALSE);
                }
            }
            return 0;
        case WM_SYSCOMMAND:
            if ((w & 0xfff0) == SC_MINIMIZE) {
                hide();
                return 0;
            }
            break;
        case WM_APP + 1:
            if (l == WM_LBUTTONUP)
                restore();
            if (l == WM_RBUTTONUP)
                tray_menu();
            return 0;
        case WM_CLOSE:
            hide();
            return 0;
        case WM_DESTROY:
            if (monitor && listener)
                monitor->UnregisterEndpointNotificationCallback(listener.Get());
            Shell_NotifyIconW(NIM_DELETE, &tray);
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(win, msg, w, l);
    }

  public:
    int run() {
        HANDLE instance = CreateEventW(nullptr, FALSE, FALSE, L"Local\\PianoBridge.Gui");
        if (!instance)
            return 1;
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            DWORD owner = 0;
            GetWindowThreadProcessId(FindWindowW(L"PianoBridge.Gui", nullptr), &owner);
            if (owner)
                AllowSetForegroundWindow(owner);
            SetEvent(instance);
            CloseHandle(instance);
            return 0;
        }
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        WNDCLASSW c{};
        c.hInstance = GetModuleHandle(nullptr);
        c.lpfnWndProc = handler;
        c.lpszClassName = L"PianoBridge.Gui";
        c.hCursor = LoadCursor(nullptr, IDC_ARROW);
        c.hIcon = LoadIcon(c.hInstance, MAKEINTRESOURCE(1));
        RegisterClass(&c);
        auto popup = c;
        popup.lpfnWndProc = list_handler;
        popup.lpszClassName = L"PianoBridge.List";
        popup.hCursor = LoadCursor(nullptr, IDC_HAND);
        RegisterClass(&popup);
        if (!CreateWindowEx(WS_EX_APPWINDOW, c.lpszClassName, L"PianoBridge",
                            WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU, 0, 0, width, height, nullptr, nullptr,
                            c.hInstance, this)) {
            CloseHandle(instance);
            return 1;
        }
        RECT r;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
        auto dpi = GetDpiForWindow(win);
        size_for(dpi, (r.left + r.right - MulDiv(width, dpi, 96)) / 2,
                 (r.top + r.bottom - MulDiv(height, dpi, 96)) / 2);

        for (;;) {
            MSG msg;
            while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    audio.reset();
                    retiring.reset();
                    CloseHandle(instance);
                    return 0;
                }
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
            DWORD result =
                MsgWaitForMultipleObjectsEx(1, &instance, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            if (result == WAIT_FAILED)
                return 1;
            if (result == 0)
                restore();
        }
    }
};

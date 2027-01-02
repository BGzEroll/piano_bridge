#pragma once
#include "audio.hpp"
#include "midi.hpp"
#include "canvas.hpp"
#include <memory>
#include <dbt.h>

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
    HWND win{};
    NOTIFYICONDATAW tray{};
    ComPtr<IMMDeviceEnumerator> monitor;
    ComPtr<changes> listener;
    ui_wake wake;
    std::unique_ptr<audio_engine> audio, retiring;
    bool exiting = false;
    std::unique_ptr<midi_monitor> midi;
    vector<endpoint> inputs;
    vector<wstring> names[2];
    wstring selected_id[2], output, config_path;
    int selected[2]{}, menu = -1, hover = -1, focus = -1, cursor = 0, scroll = 0;
    float levels[2]{}, peaks[2]{}, strength = 0, pressure = 0;
    std::array<float, 88> notes{};
    int velocity = 0, pedal = 0;
    bool tracking = false, connected = false;
    static constexpr int width = 752, height = 388;
    static constexpr int top(int i) { return 106 + i * 101; }
    void config(bool save) {
        if (save) {
            if (auto f = _wfopen(config_path.c_str(), L"wb")) {
                fprintf(f, "capture=%s\nsource=%s\n", utf8(selected_id[0]).c_str(),
                        utf8(selected_id[1]).c_str());
                fclose(f);
            }
            return;
        }
        wchar_t path[MAX_PATH];
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        config_path = wstring(path).substr(0, wstring(path).find_last_of(L"\\/") + 1) + L"config.ini";
        if (auto f = _wfopen(config_path.c_str(), L"rb")) {
            std::map<wstring, wstring> values;
            char line[4096];
            while (fgets(line, sizeof line, f)) {
                int bytes = strcspn(line, "\r\n");
                wstring s(bytes, 0);
                s.resize(MultiByteToWideChar(CP_UTF8, 0, line, bytes, s.data(), bytes));
                auto sep = s.find(L'=');
                if (sep != wstring::npos)
                    values[s.substr(0, sep)] = s.substr(sep + 1);
            }
            fclose(f);
            selected_id[0] = values[L"capture"];
            selected_id[1] = values[L"source"];
        }
    }
    void paint_later() {
        invalid = true;
        InvalidateRect(win, nullptr, FALSE);
    }
    void appearance() {
        DWORD light = 1, size = sizeof(light);
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
        BOOL dark = !light;
        theme(dark);
        DwmSetWindowAttribute(win, 20, &dark, sizeof dark);
        paint_later();
    }

    double last_frame = 0;
    bool repaint = false, animating = false, frame_slot = false;
    void animation() {
        animating = true;
        last_frame = 0;
    }
    void tick() {
        const double t = now();
        const double dt = last_frame ? t - last_frame : 0;
        last_frame = t;
        animating = false;
        auto change = [&](float &current, float next) {
            if (current != next) {
                current = next;
                repaint = true;
            }
        };
        auto approach = [&](float &current, float target, double tau) {
            if (current == target)
                return;
            float next = target + (current - target) * float(exp(-dt / tau));
            if (fabsf(next - target) < .003f)
                next = target;
            else
                animating = true;
            change(current, next);
        };
        if (audio) {
            auto &a = audio->stats;
            bool running = a.running;
            if (connected != running) {
                connected = running;
                invalid = true;
                repaint = true;
            }
            for (int i = 0; i < 2; i++) {
                float peak = a.level[i].exchange(0);
                float v = std::clamp(1 + log10f(std::max(1e-4f, peak)) / 3, 0.f, 1.f);
                change(levels[i], std::max(v, levels[i] - float(.0011 * dt)));
                change(peaks[i], std::max(v, peaks[i] - float(.00042 * dt)));
                if (peaks[i] > 0)
                    animating = true;
            }
        }
        if (midi) {
            int maximum = midi->maximum();
            for (int k = 21; k <= 108; k++) {
                int v = midi->keys[k];
                int strike = midi->strikes[k].exchange(0);
                float &key = notes[k - 21];
                if (strike) {
                    change(key, .32f + .68f * std::max(v, strike) / 127.f);
                    animating = true;
                } else
                    approach(key, v ? .32f + .68f * v / 127.f : 0, 25);
            }
            int cc = midi->pedal;
            if (maximum != velocity || cc != pedal)
                repaint = true;
            velocity = maximum;
            pedal = cc;
            approach(strength, velocity / 127.f, velocity > strength * 127 ? 9 : 25);
            approach(pressure, pedal / 127.f, 14);
        }
    }

    void clear_keys() {
        notes.fill(0);
        velocity = pedal = 0;
        strength = pressure = 0;
    }
    HRESULT audio_failure = S_OK;
    void start_audio() {
        if (!exiting && !retiring && !audio && selected[0] && SUCCEEDED(audio_failure))
            audio = std::make_unique<audio_engine>(win, &wake);
    }
    void stop_audio(HRESULT error = S_OK) {
        if (audio) {
            audio->request_stop();
            if (audio->finished)
                audio.reset();
            else
                retiring = std::move(audio);
        }
        connected = false;
        audio_failure = error;
        levels[0] = levels[1] = peaks[0] = peaks[1] = 0;
    }
    void refresh() {
        menu = -1;
        auto endpoint_list = devices();
        auto midi_list = midi_names();
        auto dest = default_out();
        names[0] = {L"关闭"};
        names[1] = {L"关闭"};
        selected[0] = selected[1] = 0;
        std::erase_if(endpoint_list, [](const endpoint &d) { return !piano_input(d); });
        for (auto &d : endpoint_list) {
            names[0].push_back(d.name);
            if (d.id == selected_id[0])
                selected[0] = names[0].size() - 1;
        }
        for (auto &name : midi_list) {
            names[1].push_back(name);
            if (name == selected_id[1])
                selected[1] = names[1].size() - 1;
        }
        inputs = std::move(endpoint_list);
        if (!selected[0])
            stop_audio();
        if (audio && output != dest)
            audio->switch_output();
        output = dest;
        start_audio();
        if (!selected[1])
            midi.reset();
        if (!midi && selected[1]) {
            auto m = std::make_unique<midi_monitor>();
            m->wake = &wake;
            if (!m->open(selected[1] - 1))
                midi = std::move(m);
        }
        if (!midi)
            clear_keys();
        animation();
        paint_later();
    }
    void choose(int index) {
        int which = menu;
        menu = -1;
        if (!which) {
            stop_audio();
            selected_id[0] = index ? inputs[index - 1].id : L"";
        } else {
            midi.reset();
            clear_keys();
            selected_id[1] = index ? names[1][index] : L"";
        }
        config(true);
        refresh();
    }
    void selector(int i) {
        float y = top(i);
        bool open = menu == i;
        bool alive = i ? bool(midi) : connected;
        text(i ? L"MIDI 输入" : L"音频输入", 28, y - 20, 118, 14, ink, true);
        wstring status = alive ? L"监听中" : !selected[i] ? L"等待连接" : L"未连接";
        if (!i && selected[i]) {
            HRESULT hr = audio ? audio->stats.sink_error.load() : audio_failure;
            if (FAILED(hr))
                alive = false;
            switch (hr) {
            case S_OK:
                status = alive ? L"监听中" : L"检测中";
                break;
            case REGDB_E_CLASSNOTREG:
                status = L"未装 ASIO4ALL";
                break;
            case asio::no_input:
                status = L"输入不可用";
                break;
            case HRESULT_FROM_WIN32(ERROR_TIMEOUT):
                status = L"ASIO 超时";
                break;
            case asio::reset_request:
                status = L"驱动已重置";
                break;
            case HRESULT_FROM_WIN32(ERROR_NOT_FOUND):
                status = L"无输出";
                break;
            case HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED):
                status = L"输出非立体声";
                break;
            case E_ACCESSDENIED:
                status = L"访问被拒";
                break;
            default:
                status = audio ? L"输出不可用" : L"ASIO 启动失败";
                break;
            }
        }
        color state = alive ? accent : amber;
        if (!selected_id[i].empty()) {
            dot(336 - status.size() * 12, y - 20, 3, state);
            text(status, 236, y - 20, 110, 12, state, false, DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
        box(28, y, 318, 40, 8, open || focus == i ? accent : hover == i ? muted : line);
        box(29, y + 1, 316, 38, 7, field);
        text(!selected[i] && !selected_id[i].empty() ? L"设备已离线" : names[i][selected[i]], 41, y + 20, 270,
             names[i][selected[i]].size() > 36 ? 13 : 14, selected_id[i].empty() ? muted : ink);
        int k = open ? -1 : 1;
        line_to(318, y + 20 - 2 * k, 323, y + 20 + 3 * k, muted);
        line_to(323, y + 20 + 3 * k, 328, y + 20 - 2 * k, muted);
    }
    void meters(bool base) {
        for (int j = 0; j < 2; j++) {
            float y = 95 + j * 24;
            if (base)
                text(j ? L"R" : L"L", 382, y, 18, 12, muted, true);
            for (int k = 0; k < 53; k++) {
                if (!base && k / 53.f >= levels[j] && !(peaks[j] > 0 && k == int(peaks[j] * 52)))
                    continue;
                auto c = k >= 51 ? ColorF(0xef755b) : k >= 46 ? ColorF(0xe0b552) : accent;
                box(404 + k * 6, y - 4, 4.5f, 8, 1, base ? track : c);
            }
        }
        if (base)
            for (int i = 0; i <= 5; i++)
                text(i == 5 ? L"0 dB" : L"−" + std::to_wstring(60 - i * 12), 387 + 62 * i, 140, 34, 11, muted,
                     false, DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    void controller(float x, int value, float progress) {
        number(value, x + 101);
        if (progress > 0)
            box(x, 226, 152 * progress, 6, 3, accent);
    }
    int rows() const { return std::min<int>(6, names[menu].size()); }
    float menu_y() const { return std::min<float>(top(menu) + 46, height - rows() * 34 - 20); }
    void popup() {
        float y = menu_y();
        int n = rows();
        for (int j = 5; j > 0; --j)
            box(28 - j, y - j + 3, 318 + j * 2, n * 34 + 10 + j * 2, 9 + j, ColorF(0, 0, 0, .035f));
        box(28, y, 318, n * 34 + 10, 9, line);
        box(29, y + 1, 316, n * 34 + 8, 8, field);
        for (int j = 0; j < n; j++) {
            int i = scroll + j;
            float cy = y + 22 + j * 34;
            if (i == cursor)
                box(33, cy - 16, 308, 32, 6, hot);
            bool chosen = i == selected[menu];
            text(names[menu][i], 41, cy, 270, 13, chosen ? accent : ink, chosen);
            if (chosen) {
                line_to(317, cy, 321, cy + 4, accent, 1.8f);
                line_to(321, cy + 4, 329, cy - 5, accent, 1.8f);
            }
        }
        int count = names[menu].size();
        if (n < count)
            box(341, y + 5 + n * 34.f * scroll / count, 2, n * n * 34.f / count, 1, muted);
    }
    void draw() {
        background([&] {
            box(28, 17, 28, 28, 7, ink);
            for (int i = 0; i < 3; i++)
                box(34 + i * 6, 23, 4, 16, 1, i == 2 ? ColorF(0x39c8ab) : bg);
            for (int i = 0; i < 2; i++)
                box(37 + i * 6, 22, 4, 10, 1, ink);
            text(L"PianoBridge", 66, 30, 220, 20, ink, true);
            if (hover == 2 || hover == 3)
                box(hover == 2 ? 658 : 700, 12, 36, 36, 7, hot);
            line_to(670, 30, 682, 30, muted);
            line_to(713, 25, 723, 35, muted);
            line_to(723, 25, 713, 35, muted);
            box(28, 59, 696, 1, 0, line);
            box(28, 167, 696, 1, 0, line);
            selector(0);
            meters(true);
            selector(1);
            text(L"力度", 382, 199, 96, 13, muted);
            text(L"延音踏板", 572, 199, 96, 13, muted);
            for (float x : {382.f, 572.f})
                box(x, 226, 152, 6, 3, track);
            keyboard(notes, true);
        });
        meters(false);
        controller(382, velocity, strength);
        controller(572, pedal, pressure);
        keyboard(notes, false);
        if (menu >= 0)
            popup();
        end();
    }

    void open(int i) {
        menu = i;
        cursor = selected[i];
        scroll = std::clamp(cursor - 2, 0, int(names[i].size()) - rows());
        focus = i;
        paint_later();
    }
    int hit(float x, float y) {
        if (menu >= 0) {
            if (x >= 28 && x < 346 && y >= menu_y() + 5 && y < menu_y() + 5 + 34 * rows())
                return 4 + scroll + int((y - menu_y() - 5) / 34);
            return -1;
        }
        if (y < 55 && x >= 655)
            return x < 698 ? 2 : 3;
        for (int i = 0; i < 2; i++)
            if (x >= 28 && x <= 346 && y >= top(i) && y <= top(i) + 40)
                return i;
        return -1;
    }
    void hide() {
        menu = -1;
        wake.armed = false;
        ShowWindow(win, SW_HIDE);
    }
    void restore() {
        if (exiting) {
            exiting = false;
            refresh();
        }
        if (!IsWindowVisible(win)) {
            if (midi)
                for (auto &pulse : midi->strikes)
                    pulse = 0;
            clear_keys();
            levels[0] = levels[1] = peaks[0] = peaks[1] = 0;
            if (audio)
                for (auto &v : audio->stats.level)
                    v = 0;
        }
        ShowWindow(win, SW_SHOWNORMAL);
        SetForegroundWindow(win);
        animation();
        paint_later();
    }
    void tray_menu() {
        HMENU m = CreatePopupMenu();
        AppendMenu(m, MF_STRING, 1, L"打开 PianoBridge");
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
        frame_slot = false;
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
            if (msg != WM_TIMER)
                SetTimer(h, 2, 1200, nullptr);
            return 0;
        }
    }
    LRESULT handle(UINT msg, WPARAM w, LPARAM l) {
        switch (msg) {
        case WM_CREATE: {
            init();
            appearance();
            config(false);
            int corner = 2;
            DwmSetWindowAttribute(win, 33, &corner, sizeof corner);
            tray.cbSize = sizeof tray;
            tray.hWnd = win;
            tray.uID = 1;
            tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
            tray.hIcon = LoadIcon(GetModuleHandle(nullptr), MAKEINTRESOURCE(1));
            tray.uCallbackMessage = WM_APP + 1;
            wcscpy(tray.szTip, L"PianoBridge");
            Shell_NotifyIconW(NIM_ADD, &tray);
            monitor = enumerator();
            listener.Attach(new changes(win));
            check(monitor->RegisterEndpointNotificationCallback(listener.Get()));
            refresh();
            return 0;
        }
        case WM_SETTINGCHANGE:
        case WM_THEMECHANGED:
            appearance();
            return 0;
        case WM_DISPLAYCHANGE:
            frame_slot = false;
            fallback = false;
            reset();
            paint_later();
            return 0;
        case WM_DPICHANGED: {
            auto p = (RECT *)l;
            size_for(LOWORD(w), p->left, p->top);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(win, &ps);
            EndPaint(win, &ps);
            repaint = true;
            return 0;
        }
        case WM_APP + 3:
            // Re-selecting while the driver shuts down only changes the
            // desired input. Never let two hosts race for the endpoint.
            if (retiring && retiring->finished) {
                retiring.reset();
                if (exiting) {
                    DestroyWindow(win);
                    return 0;
                }
                start_audio();
            }
            if (audio && audio->finished && audio->stats.error)
                stop_audio(audio->stats.error.load());
            paint_later();
            return 0;
        case WM_APP + 2:
            SetTimer(win, 2, 250, nullptr);
            return 0;
        case WM_DEVICECHANGE:
            if (w == DBT_DEVNODES_CHANGED)
                SetTimer(win, 2, 400, nullptr);
            break;
        case WM_TIMER:
            KillTimer(win, 2);
            if (audio_failure == asio::no_input || audio_failure == asio::reset_request)
                audio_failure = S_OK;
            if (audio && audio->stats.sink_error == AUDCLNT_E_DEVICE_INVALIDATED)
                audio->switch_output();
            refresh();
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
                    if (item >= 4)
                        cursor = item - 4;
                    paint_later();
                }
                SetCursor(LoadCursor(nullptr, item >= 0 ? IDC_HAND : IDC_ARROW));
                return 0;
            }
            if (menu >= 0) {
                if (item >= 4)
                    choose(item - 4);
                else {
                    menu = -1;
                    paint_later();
                }
            } else if (item == 2)
                hide();
            else if (item == 3)
                hide();
            else if (item >= 0) {
                refresh();
                open(item);
            } else if (GET_Y_LPARAM(l) < 55 * scale)
                SendMessage(win, WM_NCLBUTTONDOWN, HTCAPTION, l);
            return 0;
        }
        case WM_MOUSELEAVE:
            hover = -1;
            tracking = false;
            paint_later();
            return 0;
        case WM_MOUSEWHEEL:
            if (menu >= 0) {
                scroll = std::clamp(scroll + (GET_WHEEL_DELTA_WPARAM(w) < 0 ? 1 : -1), 0,
                                    int(names[menu].size()) - rows());
                paint_later();
            }
            return 0;
        case WM_KILLFOCUS:
            menu = focus = -1;
            paint_later();
            return 0;
        case WM_KEYDOWN:
            if (w == VK_ESCAPE)
                menu = focus = -1;
            if (w == VK_TAB) {
                menu = -1;
                focus = focus == 0 ? 1 : 0;
            }
            if (w == VK_SPACE || w == VK_RETURN || w == VK_UP || w == VK_DOWN) {
                if (menu < 0) {
                    refresh();
                    open(std::max(focus, 0));
                } else if (w == VK_SPACE || w == VK_RETURN)
                    choose(cursor);
                else {
                    cursor = std::clamp(cursor + (w == VK_DOWN ? 1 : -1), 0, int(names[menu].size()) - 1);
                    scroll = std::clamp(scroll, cursor - rows() + 1, cursor);
                }
            }
            paint_later();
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
        ShowWindow(win, SW_SHOW);
        animation();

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
            bool visible = IsWindowVisible(win);
            bool pending = visible && (repaint || animating);
            // Take a fresh input snapshot only when DXGI can accept a frame.
            if (pending) {
                try {
                    prepare(win);
                    if (frame_slot || !ready) {
                        wake.armed = true;
                        tick();
                        if (repaint || animating) {
                            repaint = false;
                            draw();
                            frame_slot = false;
                            if (!ready && animating)
                                DwmFlush();
                        }
                        continue;
                    }
                } catch (HRESULT) {
                    bool retry = bool(swap);
                    reset();
                    frame_slot = false;
                    fallback = true;
                    repaint = retry;
                    animating = false;
                    continue;
                }
            }
            HANDLE handles[] = {instance, wake.changed.h, ready};
            DWORD result = MsgWaitForMultipleObjectsEx(pending   ? 3
                                                       : visible ? 2
                                                                 : 1,
                                                       handles, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            if (result == WAIT_FAILED)
                return 1;
            if (result == 0)
                restore();
            if (result == 1 && visible)
                animating = true;
            if (result == 2 && pending)
                frame_slot = true;
        }
    }
};

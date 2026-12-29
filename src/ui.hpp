#pragma once
#include "audio.hpp"
#include "midi.hpp"
#include <commctrl.h>
#include <memory>
#include <map>

struct settings {
    wstring path;
    std::map<wstring, wstring> values;
    settings() {
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        path = wstring(exe).substr(0, wstring(exe).find_last_of(L"\\/") + 1) + L"config.ini";
        if (auto f = _wfopen(path.c_str(), L"rb")) {
            char line[8192];
            while (fgets(line, sizeof line, f)) {
                int bytes = strlen(line);
                wstring s(MultiByteToWideChar(CP_UTF8, 0, line, bytes, nullptr, 0), 0);
                MultiByteToWideChar(CP_UTF8, 0, line, bytes, s.data(), s.size());
                auto split = s.find(L'=');
                if (split != wstring::npos)
                    values[s.substr(0, split)] = s.substr(split + 1, s.find_first_of(L"\r\n") - split - 1);
            }
            fclose(f);
        }
    }
    void save() {
        if (auto f = _wfopen(path.c_str(), L"wb")) {
            for (auto &[key, value] : values)
                fprintf(f, "%s\n", utf8(key + L"=" + value).c_str());
            fclose(f);
        }
    }
};

class window {
    HWND win{}, ain{}, aout{}, mode{}, volume{}, level{}, audio_button{}, audio_info{}, metrics{};
    HWND minput{}, targets{}, midi_button{}, midi_info{};
    HFONT body{}, heading{}, brand{};
    HBRUSH white = CreateSolidBrush(RGB(255, 255, 255));
    NOTIFYICONDATAW tray{};
    settings config;
    auto &value(const wchar_t *k) { return config.values[k]; }
    vector<endpoint> endpoints;
    vector<wstring> sources, sinks;
    std::unique_ptr<audio_engine> audio;
    std::unique_ptr<midi_router> midi;
    bool want_audio = false, want_midi = false;
    int dpi = 96;
    int px(int x) const { return MulDiv(x, dpi, 96); }
    static constexpr UINT tray_message = WM_APP + 1;
    static constexpr int audio_id = 100, midi_id = 101, exit_id = 102, refresh_id = 103, show_id = 104;
    HFONT font(int size, int weight) {
        return CreateFontW(-px(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                           L"Microsoft YaHei UI");
    }
    HWND control(const wchar_t *type, const wchar_t *text, DWORD style, int x, int y, int w, int h,
                 int id = 0, HFONT face = nullptr) {
        HWND child = CreateWindowW(type, text, WS_CHILD | WS_VISIBLE | style, px(x), px(y), px(w), px(h), win,
                                   (HMENU)INT_PTR(id), nullptr, nullptr);
        SendMessage(child, WM_SETFONT, WPARAM(face ? face : body), FALSE);
        return child;
    }
    HWND label(const wchar_t *text, int x, int y, int width, int height = 24, HFONT face = nullptr) {
        return control(L"STATIC", text, SS_NOPREFIX, x, y, width, height, 0, face);
    }
    HWND combo(int x, int y, int width) {
        return control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x, y, width, 320);
    }
    static int selected(HWND h) { return SendMessage(h, CB_GETCURSEL, 0, 0); }
    static void choose(HWND h, int i) { SendMessage(h, CB_SETCURSEL, i, 0); }
    static int add(HWND h, const wstring &s) { return SendMessage(h, CB_ADDSTRING, 0, LPARAM(s.c_str())); }
    static void show(HWND h, const wstring &s) {
        wchar_t old[1024];
        GetWindowTextW(h, old, 1024);
        if (s != old)
            SetWindowTextW(h, s.c_str());
    }
    int gain() { return SendMessage(volume, TBM_GETPOS, 0, 0); }
    void update_gain() {
        show(level, std::to_wstring(gain()) + L"%");
        if (audio)
            audio->gain = gain() * .01f;
    }
    void init() {
        dpi = GetDpiForWindow(win);
        body = font(14, 400);
        heading = font(17, 600);
        brand = font(24, 700);
        RECT r{0, 0, px(660), px(654)};
        AdjustWindowRectExForDpi(&r, GetWindowLong(win, GWL_STYLE), FALSE, 0, dpi);
        SetWindowPos(win, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
        label(L"PianoBridge", 26, 15, 268, 38, brand);
        control(L"BUTTON", L"刷新设备", BS_PUSHBUTTON | WS_TABSTOP, 448, 18, 94, 30, refresh_id);
        control(L"BUTTON", L"退出", BS_PUSHBUTTON | WS_TABSTOP, 550, 18, 84, 30, exit_id);
        label(L"音频桥接", 26, 74, 170, 26, heading);
        audio_button =
            control(L"BUTTON", L"启动音频", BS_DEFPUSHBUTTON | WS_TABSTOP, 514, 69, 120, 34, audio_id);
        label(L"输入", 26, 116, 60);
        ain = combo(94, 112, 540);
        label(L"输出", 26, 156, 60);
        aout = combo(94, 152, 540);
        label(L"缓冲", 26, 196, 60);
        mode = combo(94, 192, 206);
        for (auto text :
             {L"自动低延迟  ·  2 ms", L"实验低余量  ·  1.2 ms", L"高余量  ·  5 ms", L"系统默认周期 / 满缓冲"})
            add(mode, text);
        choose(mode, std::clamp(_wtoi(value(L"mode").c_str()), 0, 3));
        label(L"音量", 322, 196, 48);
        volume = control(TRACKBAR_CLASSW, L"", TBS_NOTICKS | WS_TABSTOP, 369, 192, 208, 30);
        SendMessage(volume, TBM_SETRANGE, FALSE, MAKELONG(0, 100));
        SendMessage(volume, TBM_SETPOS, TRUE, value(L"gain").empty() ? 100 : _wtoi(value(L"gain").c_str()));
        level = label(L"", 583, 196, 51);
        update_gain();
        audio_info = label(L"请选择录音端点。回环输入仅用于转接其他播放设备。", 26, 238, 608, 48);
        metrics = label(L"等待音频流", 26, 291, 608, 52);
        label(L"MIDI 路由", 26, 371, 200, 28, heading);
        midi_button =
            control(L"BUTTON", L"启动 MIDI", BS_PUSHBUTTON | WS_TABSTOP, 514, 365, 120, 34, midi_id);
        label(L"输入", 26, 413, 60);
        minput = combo(94, 409, 540);
        label(L"输出", 26, 453, 60);
        targets = control(L"LISTBOX", L"",
                          LBS_MULTIPLESEL | LBS_NOINTEGRALHEIGHT | WS_BORDER | WS_VSCROLL | WS_TABSTOP, 94,
                          449, 540, 75);
        label(L"单击可多选，再次单击取消。留空时仅监测输入。", 94, 529, 540);
        midi_info = label(L"等待 MIDI 消息", 26, 560, 608, 50);
        label(L"关闭窗口后继续在托盘运行。双击托盘图标返回。", 26, 620, 608);
        tray.cbSize = sizeof tray;
        tray.hWnd = win;
        tray.uID = 1;
        tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        tray.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
        tray.uCallbackMessage = tray_message;
        wcscpy(tray.szTip, L"PianoBridge");
        Shell_NotifyIconW(NIM_ADD, &tray);
        want_audio = value(L"audio") == L"1";
        want_midi = value(L"midi") == L"1";
        refresh();
        SetTimer(win, 1, 200, nullptr);
        SetTimer(win, 2, 3000, nullptr);
    }
    void remember() {
        int i = selected(ain), j = selected(aout);
        if (i >= 0)
            value(L"capture") = endpoints[i].id;
        if (j >= 0)
            value(L"render") = j ? endpoints[SendMessage(aout, CB_GETITEMDATA, j, 0)].id : L"";
        value(L"mode") = std::to_wstring(selected(mode));
        value(L"gain") = std::to_wstring(gain());
        if (selected(minput) >= 0)
            value(L"source") = sources[selected(minput)];
        wstring names;
        for (int k = 0; k < int(sinks.size()); k++)
            if (SendMessage(targets, LB_GETSEL, k, 0) > 0)
                names += sinks[k] + L"|";
        if (!want_midi || midi)
            value(L"targets") = names;
        value(L"audio") = want_audio ? L"1" : L"0";
        value(L"midi") = want_midi ? L"1" : L"0";
    }
    void refresh() {
        endpoints = devices();
        sources = midi_names(false);
        sinks = midi_names(true);
        for (HWND h : {ain, aout, minput})
            SendMessage(h, CB_RESETCONTENT, 0, 0);
        SendMessage(targets, LB_RESETCONTENT, 0, 0);
        add(aout, L"跟随系统默认输出");
        if (value(L"render").empty())
            choose(aout, 0);
        for (int i = 0; i < int(endpoints.size()); i++) {
            auto &d = endpoints[i];
            add(ain, (d.playback ? L"[回环]  " : L"") + d.name);
            if (d.id == value(L"capture") || (value(L"capture").empty() && !d.playback && selected(ain) < 0))
                choose(ain, i);
            if (d.playback) {
                int j = add(aout, d.name);
                SendMessage(aout, CB_SETITEMDATA, j, i);
                if (d.id == value(L"render"))
                    choose(aout, j);
            }
        }
        for (auto &s : sources) {
            int i = add(minput, s);
            if (s == value(L"source") || (value(L"source").empty() && !i))
                choose(minput, i);
        }
        for (auto &name : sinks) {
            int k = SendMessage(targets, LB_ADDSTRING, 0, LPARAM(name.c_str()));
            if ((L"|" + value(L"targets")).find(L"|" + name + L"|") != wstring::npos)
                SendMessage(targets, LB_SETSEL, TRUE, k);
        }
        if (want_audio && !audio)
            start_audio();
        if (want_midi && !midi)
            start_midi();
        buttons();
    }
    void buttons() {
        for (auto h : {ain, aout, mode})
            EnableWindow(h, !want_audio);
        for (auto h : {minput, targets})
            EnableWindow(h, !want_midi);
        show(audio_button, want_audio ? L"停止音频" : L"启动音频");
        show(midi_button, want_midi ? L"停止 MIDI" : L"启动 MIDI");
    }
    wstring active_out;
    void start_audio() {
        if (selected(ain) < 0 || selected(aout) < 0) {
            show(audio_info, L"等待已选音频设备连接");
            return;
        }
        active_out = value(L"render").empty() ? default_out() : value(L"render");
        if (active_out.empty()) {
            show(audio_info, L"未找到播放设备");
            return;
        }
        auto &in = endpoints[selected(ain)];
        if (in.id == active_out) {
            want_audio = false;
            show(audio_info, L"回环输入与播放输出相同，已阻止反馈。");
            return;
        }
        int m = selected(mode);
        audio = std::make_unique<audio_engine>(audio_config{in, active_out, m != 3,
                                                            m == 1   ? 1.2
                                                            : m == 2 ? 5.
                                                                     : 2.},
                                               gain() * .01f);
        show(audio_info, L"正在连接音频端点…");
    }
    void start_midi() {
        vector<UINT> out;
        for (UINT i = 0; i < sinks.size(); i++)
            if (SendMessage(targets, LB_GETSEL, i, 0) > 0)
                out.push_back(i);
        auto &names = value(L"targets");
        if (selected(minput) < 0 || out.size() != size_t(std::count(names.begin(), names.end(), L'|'))) {
            show(midi_info, L"等待已选 MIDI 端口连接");
            return;
        }
        midi = std::make_unique<midi_router>();
        try {
            midi->start(selected(minput), out);
        } catch (MMRESULT code) {
            midi.reset();
            show(midi_info, L"WinMM 无法打开端口，错误码 " + std::to_wstring(code));
        }
    }
    void tick() {
        wchar_t s[512];
        if (audio) {
            auto &a = audio->stats;
            if (a.error) {
                swprintf(s, 512, L"端点不可用，正在重试  ·  0x%08lX", a.error.load());
                show(audio_info, s);
                audio.reset();
            } else if (a.running && IsWindowVisible(win)) {
                show(audio_info, L"采集    " + a.input + L"\r\n播放    " + a.output);
                swprintf(s, 512,
                         L"软件估算 %.2f ms     队列 %.2f ms     时钟修正 %+.1f ppm     比率 %.6f\r\n时钟差 "
                         L"%+.1f ppm    欠载 %d    溢出 %d    采集不连续 %d    播放迟到 %d",
                         a.estimate.load(), a.queue.load(), a.ppm.load(), a.ratio.load(), a.clock_diff.load(),
                         a.under.load(), a.over.load(), a.gap.load(), a.late.load());
                show(metrics, s);
            }
        }
        if (midi && IsWindowVisible(win)) {
            auto &m = *midi;
            DWORD data = m.last, note = m.note;
            swprintf(s, 512,
                     L"%u 条    最近 %02lX %02lX %02lX    按下 %d    音符 %lu    力度 %lu    CC64 "
                     L"%d\r\n时间戳 %lu ms    转发 %.3f ms    丢失 %u    错误 %u",
                     m.count.load(), data & 255, (data >> 8) & 127, (data >> 16) & 127, m.keys.load(),
                     (note >> 8) & 127, (note >> 16) & 127, m.sustain.load(), m.timestamp.load(),
                     m.elapsed.load(), m.lost.load(), m.errors.load());
            show(midi_info, s);
        }
    }
    void reconnect() {
        if (audio && value(L"render").empty() && active_out != default_out())
            audio.reset();
        if (midi && (midi_names(false) != sources || midi_names(true) != sinks))
            midi.reset();
        if ((want_audio && !audio) || (want_midi && !midi)) {
            remember();
            refresh();
        }
    }
    void command(int id) {
        if (id == exit_id) {
            DestroyWindow(win);
            return;
        }
        if (id == show_id) {
            ShowWindow(win, SW_RESTORE);
            SetForegroundWindow(win);
            return;
        }
        if (id != audio_id && id != midi_id && id != refresh_id)
            return;
        remember();
        if (id == refresh_id) {
            if (midi && (midi_names(false) != sources || midi_names(true) != sinks))
                midi.reset();
            refresh();
        }
        if (id == audio_id) {
            want_audio = !want_audio;
            if (want_audio)
                start_audio();
            else {
                audio.reset();
                show(audio_info, L"音频已停止");
                show(metrics, L"");
            }
        }
        if (id == midi_id) {
            want_midi = !want_midi;
            if (want_midi)
                start_midi();
            else {
                midi.reset();
                show(midi_info, L"MIDI 已停止");
            }
        }
        buttons();
        remember();
        config.save();
    }
    static LRESULT CALLBACK handler(HWND h, UINT msg, WPARAM w, LPARAM l) {
        auto self = reinterpret_cast<window *>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            self = static_cast<window *>(reinterpret_cast<CREATESTRUCT *>(l)->lpCreateParams);
            self->win = h;
            SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(self));
        }
        if (!self)
            return DefWindowProcW(h, msg, w, l);
        static const UINT taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
        if (msg == taskbar_created) {
            Shell_NotifyIconW(NIM_ADD, &self->tray);
            return 0;
        }
        try {
            return self->handle(msg, w, l);
        } catch (HRESULT) {
            show(self->audio_info, L"设备枚举失败，请刷新设备。");
            return 0;
        }
    }
    LRESULT handle(UINT msg, WPARAM w, LPARAM l) {
        switch (msg) {
        case WM_CREATE:
            init();
            return 0;
        case WM_COMMAND:
            command(LOWORD(w));
            return 0;
        case WM_HSCROLL:
            update_gain();
            return 0;
        case WM_TIMER:
            if (w == 1)
                tick();
            else
                reconnect();
            return 0;
        case WM_CTLCOLORSTATIC: {
            auto dc = HDC(w);
            SetTextColor(dc, RGB(29, 53, 68));
            SetBkMode(dc, TRANSPARENT);
            return LRESULT(white);
        }
        case WM_PAINT: {
            PAINTSTRUCT p;
            auto dc = BeginPaint(win, &p);
            for (int y : {58, 353, 610}) {
                RECT r{px(26), px(y), px(634), px(y + 1)};
                FillRect(dc, &r, GetSysColorBrush(COLOR_3DFACE));
            }
            EndPaint(win, &p);
            return 0;
        }
        case tray_message:
            if (l == WM_LBUTTONDBLCLK)
                command(show_id);
            if (l == WM_RBUTTONUP) {
                HMENU menu = CreatePopupMenu();
                AppendMenu(menu, MF_STRING, show_id, L"打开 PianoBridge");
                AppendMenu(menu, MF_STRING, exit_id, L"退出");
                POINT pt;
                GetCursorPos(&pt);
                SetForegroundWindow(win);
                TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, win, nullptr);
                DestroyMenu(menu);
            }
            return 0;
        case WM_CLOSE:
            ShowWindow(win, SW_HIDE);
            return 0;
        case WM_DESTROY:
            remember();
            config.save();
            Shell_NotifyIconW(NIM_DELETE, &tray);
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(win, msg, w, l);
    }

  public:
    int run() {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
        InitCommonControls();
        WNDCLASSW c{};
        c.hInstance = GetModuleHandleW(nullptr);
        c.lpfnWndProc = handler;
        c.lpszClassName = L"PianoBridge";
        c.hbrBackground = white;
        c.hCursor = LoadCursor(nullptr, IDC_ARROW);
        c.hIcon = LoadIcon(c.hInstance, MAKEINTRESOURCE(1));
        RegisterClassW(&c);
        if (!CreateWindowW(c.lpszClassName, L"PianoBridge",
                           WS_OVERLAPPED | WS_CAPTION | WS_MINIMIZEBOX | WS_SYSMENU | WS_VISIBLE |
                               WS_CLIPCHILDREN,
                           CW_USEDEFAULT, CW_USEDEFAULT, 640, 640, nullptr, nullptr, c.hInstance, this))
            return 1;
        MSG msg;
        while (GetMessage(&msg, nullptr, 0, 0) > 0)
            if (!IsDialogMessageW(win, &msg)) {
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
        for (auto obj : {body, heading, brand})
            DeleteObject(obj);
        DeleteObject(white);
        return 0;
    }
};

#include "windows.hpp"
#include "midi.hpp"
// Only return correlations; no mixed audio is saved.
void confirm_sound() {
    apartment com;
    auto d = activate(default_out());
    format f;
    check(d->GetMixFormat(&f.w));
    if (f.tag() != 3 || f.w->nChannels != 2 || f.w->nSamplesPerSec != 48000)
        return;
    check(d->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 400000, 0, f.w, nullptr));
    ComPtr<IAudioCaptureClient> cap;
    check(d->GetService(IID_PPV_ARGS(&cap)));
    HMIDIOUT out{};
    for (UINT i = 0; i < midiOutGetNumDevs(); ++i) {
        MIDIOUTCAPSW c{};
        if (!midiOutGetDevCapsW(i, &c, sizeof c) && wstring(c.szPname) == L"Roland Digital Piano") {
            midiOutOpen(&out, i, 0, 0, CALLBACK_NULL);
            break;
        }
    }
    if (!out)
        return;
    vector<float> signal;
    signal.reserve(96000);
    check(d->Start());
    std::thread sender([out] {
        Sleep(120);
        midiOutShortMsg(out, 0x133c90);
        Sleep(125);
        midiOutShortMsg(out, 0x3c80);
        midiOutShortMsg(out, 0x40b0);
        midiOutClose(out);
    });
    auto end = now() + 700;
    while (now() < end) {
        Sleep(3);
        for (;;) {
            BYTE *p;
            DWORD flags;
            UINT32 count;
            auto hr = cap->GetBuffer(&p, &count, &flags, nullptr, nullptr);
            if (hr == AUDCLNT_S_BUFFER_EMPTY)
                break;
            check(hr);
            for (unsigned k = 0; k < 2 * count; k++)
                signal.push_back(flags & AUDCLNT_BUFFERFLAGS_SILENT ? 0 : ((float *)p)[k]);
            check(cap->ReleaseBuffer(count));
        }
    }
    sender.join();
    d->Stop();
    auto ref = fopen("out128.raw", "rb");
    if (!ref)
        return;
    static float note[192000];
    fread(note, 4, 192000, ref);
    fclose(ref);
    int start = 0;
    while (start < 189000 && fabs(note[start]) < .00022)
        start += 2;
    if (start >= 189000)
        return;
    for (int c = 0; c < 2; c++) {
        double best = 0;
        for (size_t i = c; i + 2880 < signal.size(); i += 2) {
            double xy = 0, xx = 0, yy = 0;
            for (int k = 0; k < 2880; k += 2) {
                double x = signal[i + k], y = note[start + k + c];
                xy += x * y;
                xx += x * x;
                yy += y * y;
            }
            best = std::max(best, xy / std::sqrt(1e-30 + xx * yy));
        }
        printf("tray_note_ch%d_correlation=%.6f\n", c, best);
    }
}
#include <tlhelp32.h>
#include <cstdio>
#include <vector>
DWORD child(DWORD pid) {
    auto snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof pe;
    DWORD id = 0;
    if (Process32FirstW(snap, &pe))
        do {
            if (pe.th32ParentProcessID == pid && !_wcsicmp(pe.szExeFile, L"PianoBridge.exe"))
                id = pe.th32ProcessID;
        } while (Process32NextW(snap, &pe));
    CloseHandle(snap);
    return id;
}
void shot(HWND h, const char *name) {
    RECT r;
    GetWindowRect(h, &r);
    int w = r.right - r.left, v = r.bottom - r.top;
    auto dc = GetDC(h), mem = CreateCompatibleDC(dc);
    auto b = CreateCompatibleBitmap(dc, w, v);
    auto old = SelectObject(mem, b);
    PrintWindow(h, mem, 2);
    SelectObject(mem, old);
    BITMAPINFO info{};
    auto &bi = info.bmiHeader;
    bi.biSize = 40;
    bi.biWidth = w;
    bi.biHeight = v;
    bi.biPlanes = 1;
    bi.biBitCount = 32;
    std::vector<BYTE> bytes(w * v * 4);
    GetDIBits(mem, b, 0, v, bytes.data(), &info, DIB_RGB_COLORS);
    BITMAPFILEHEADER header{19778, DWORD(54 + bytes.size()), 0, 0, 54};
    auto f = fopen(name, "wb");
    fwrite(&header, 14, 1, f);
    fwrite(&bi, 40, 1, f);
    fwrite(bytes.data(), 1, bytes.size(), f);
    fclose(f);
    DeleteObject(b);
    DeleteDC(mem);
    ReleaseDC(h, dc);
}
int main() {
    setbuf(stdout, nullptr);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FindWindowW(L"PianoBridge.Gui", nullptr))
        return 9;
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION a{};
    if (!CreateProcessW(L"PianoBridge.exe", nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &a))
        return 1;
    WaitForInputIdle(a.hProcess, 3000);
    Sleep(1500);
    auto h = FindWindowW(L"PianoBridge.Gui", nullptr);
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (!h || pid != a.dwProcessId)
        return 2;
    auto host = child(pid);
    printf("child_running=%d visible=%d\n", host != 0, !!IsWindowVisible(h));
    shot(h, "start.bmp");
    SendMessageW(h, WM_SYSCOMMAND, SC_MINIMIZE, 0);
    Sleep(500);
    confirm_sound();
    printf("min_hidden=%d host_same=%d\n", !IsWindowVisible(h), host == child(pid));
    SendMessageW(h, WM_APP + 1, 0, WM_LBUTTONUP);
    Sleep(250);
    printf("tray_restore=%d\n", !!IsWindowVisible(h));
    SendMessageW(h, WM_SYSCOMMAND, SC_CLOSE, 0);
    Sleep(350);
    printf("close_hidden=%d\n", !IsWindowVisible(h));
    PROCESS_INFORMATION b{};
    if (!CreateProcessW(L"PianoBridge.exe", nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &b))
        return 3;
    auto second = WaitForSingleObject(b.hProcess, 3000);
    Sleep(300);
    printf("second_exit=%lu restored=%d host_same=%d\n", second, !!IsWindowVisible(h), host == child(pid));
    CloseHandle(b.hThread);
    CloseHandle(b.hProcess);
    auto key = [&](UINT k) { SendMessageW(h, WM_KEYDOWN, k, 0); };
    key(VK_RETURN);
    key(VK_UP);
    key(VK_RETURN);
    Sleep(400);
    printf("input_closed=%d\n", child(pid) == 0);
    shot(h, "off.bmp");
    key(VK_RETURN);
    key(VK_DOWN);
    key(VK_RETURN);
    Sleep(1500);
    printf("input_restored=%d\n", child(pid) && host != child(pid));
    shot(h, "restart.bmp");
    SetForegroundWindow(h);
    PostMessageW(h, WM_APP + 1, 0, WM_RBUTTONUP);
    Sleep(250);
    FILE *f = fopen("own.txt", "w");
    fprintf(f, "%lu", pid);
    fclose(f);
    CloseHandle(a.hThread);
    CloseHandle(a.hProcess);
    return 0;
}

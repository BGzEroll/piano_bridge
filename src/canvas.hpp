#pragma once
#include "windows.hpp"
#include <d2d1.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <dwrite.h>
#include <dwmapi.h>
#include <array>
#include <map>
#include <windowsx.h>
using color = D2D1_COLOR_F;

using namespace D2D1;

inline color mix(color a, color b, float f) {
    return ColorF(a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f);
}
struct palette {
    color bg, ink, muted, line, field, accent, track, hot, amber;
    void theme(bool dark) {
        auto pick = [&](int light, int night) { return ColorF(dark ? night : light); };
        bg = pick(0xf7f9fa, 0x171b21);
        ink = pick(0x181e27, 0xf4f6fa);
        muted = pick(0x667181, 0x9da8b7);
        line = pick(0xdce1e7, 0x343a43);
        field = pick(0xffffff, 0x232830);
        accent = pick(0x008675, 0x4bdec2);
        track = pick(0xdfe5ea, 0x383f49);
        hot = pick(0xe9eef1, 0x303742);
        amber = pick(0xb56815, 0xf1b765);
    }
};
struct canvas : palette {
    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteFactory> write;
    ComPtr<ID2D1RenderTarget> dc;
    ComPtr<ID2D1SolidColorBrush> brush;
    std::map<int, ComPtr<IDWriteTextFormat>> fonts;
    float scale = 1;
    ComPtr<ID2D1BitmapRenderTarget> layer;
    ComPtr<ID2D1Bitmap> backdrop;
    bool invalid = true, fallback = false;
    ComPtr<IDWriteTextLayout> digits[128];
    void init() {
        check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()));
        check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                  reinterpret_cast<IUnknown **>(write.GetAddressOf())));
    }
    ComPtr<ID3D11Device> gpu;
    ComPtr<IDXGISwapChain2> swap;
    HANDLE ready{};
    ~canvas() { reset(); }
    void reset() {
        backdrop.Reset();
        layer.Reset();
        invalid = true;
        brush.Reset();
        dc.Reset();
        if (ready) {
            CloseHandle(ready);
            ready = nullptr;
        }
        swap.Reset();
        gpu.Reset();
    }
    void hardware(HWND hwnd, UINT w, UINT h, D2D1_RENDER_TARGET_PROPERTIES props) {
        check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                nullptr, 0, D3D11_SDK_VERSION, &gpu, nullptr, nullptr));
        ComPtr<IDXGIDevice> device;
        check(gpu.As(&device));
        ComPtr<IDXGIAdapter> adapter;
        check(device->GetAdapter(&adapter));
        ComPtr<IDXGIFactory2> dxgi;
        check(adapter->GetParent(IID_PPV_ARGS(&dxgi)));
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = w;
        desc.Height = h;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        desc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
        ComPtr<IDXGISwapChain1> chain;
        check(dxgi->CreateSwapChainForHwnd(gpu.Get(), hwnd, &desc, nullptr, nullptr, &chain));
        dxgi->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
        check(chain.As(&swap));
        check(swap->SetMaximumFrameLatency(1));
        ready = swap->GetFrameLatencyWaitableObject();
        if (!ready)
            throw HRESULT(E_FAIL);
        ComPtr<IDXGISurface> surface;
        check(swap->GetBuffer(0, IID_PPV_ARGS(&surface)));
        props.pixelFormat = PixelFormat(desc.Format, D2D1_ALPHA_MODE_IGNORE);
        check(factory->CreateDxgiSurfaceRenderTarget(surface.Get(), &props, &dc));
    }
    void prepare(HWND hwnd) {
        if (dc)
            return;
        RECT r;
        GetClientRect(hwnd, &r);
        auto props = RenderTargetProperties();
        props.dpiX = props.dpiY = scale * 96;
        if (!fallback) {
            try {
                hardware(hwnd, r.right, r.bottom, props);
            } catch (HRESULT) {
                reset();
                fallback = true;
            }
        }
        if (fallback) {
            props.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
            ComPtr<ID2D1HwndRenderTarget> software;
            check(factory->CreateHwndRenderTarget(
                props, HwndRenderTargetProperties(hwnd, SizeU(r.right, r.bottom)), &software));
            dc = software;
        }
        check(dc->CreateSolidColorBrush(ColorF(0, 0, 0), &brush));
        dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    }
    // Cache the controls and unpressed keyboard in the target's resource domain.
    template <class Draw> void background(Draw draw) {
        if (!layer) {
            check(dc->CreateCompatibleRenderTarget(&layer));
            check(layer->GetBitmap(&backdrop));
        }
        if (invalid) {
            auto screen = dc;
            dc = layer;
            dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
            dc->BeginDraw();
            dc->Clear(bg);
            draw();
            HRESULT hr = dc->EndDraw();
            dc = screen;
            check(hr);
            invalid = false;
        }
        dc->BeginDraw();
        dc->DrawBitmap(backdrop.Get());
    }
    void end() {
        check(dc->EndDraw());
        if (swap)
            check(swap->Present(1, 0));
    }

    ID2D1Brush *paint(color c) {
        brush->SetColor(c);
        return brush.Get();
    }
    void box(float x, float y, float w, float h, float radius, color fill) {
        dc->FillRoundedRectangle(RoundedRect(RectF(x, y, x + w, y + h), radius, radius), paint(fill));
    }
    void line_to(float x, float y, float u, float v, color c, float width = 1.4f) {
        dc->DrawLine(Point2F(x, y), Point2F(u, v), paint(c), width);
    }
    void dot(float x, float y, float r, color c) { dc->FillEllipse(Ellipse(Point2F(x, y), r, r), paint(c)); }
    IDWriteTextFormat *font(int size, bool strong) {
        auto &fmt = fonts[size * 2 + strong];
        if (!fmt) {
            check(write->CreateTextFormat(
                L"Segoe UI", nullptr, strong ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"zh-cn", &fmt));
            fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            ComPtr<IDWriteInlineObject> ellipsis;
            write->CreateEllipsisTrimmingSign(fmt.Get(), &ellipsis);
            DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            fmt->SetTrimming(&trim, ellipsis.Get());
        }
        return fmt.Get();
    }
    void text(const wstring &s, float x, float y, float w, int size, color c, bool strong = false,
              DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING) {
        auto fmt = font(size, strong);
        fmt->SetTextAlignment(align);
        dc->DrawText(s.c_str(), s.size(), fmt, RectF(x, y - size, x + w, y + size), paint(c),
                     D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void number(int value, float x) {
        auto &layout = digits[value];
        if (!layout) {
            auto s = std::to_wstring(value);
            check(write->CreateTextLayout(s.c_str(), s.size(), font(19, true), 51, 38, &layout));
            layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
            layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
        dc->DrawTextLayout(Point2F(x, 180), layout.Get(), paint(ink));
    }
    void keyboard(const std::array<float, 88> &notes, bool base) {
        constexpr float left = 28, top = 266, width = 696, h = 92;
        if (base)
            box(left - 1, top - 1, width + 2, h + 2, 5, mix(ColorF(0xa3acb5), bg, .14f));
        auto edge = [&](int i) { return roundf((left + i * width / 52) * scale) / scale; };
        constexpr bool black[] = {false, true,  false, true,  false, false,
                                  true,  false, true,  false, true,  false};
        for (int pass = 0; pass < 2; pass++) {
            int white = 0;
            for (int key = 21; key <= 108; key++) {
                int pc = key % 12;
                float power = base ? 0 : notes[key - 21];
                float x = edge(white);
                if (!black[pc]) {
                    float w = edge(++white) - x - 1 / scale;
                    if (pass || (!base && !power))
                        continue;
                    auto face =
                        mix(bg.r < .5f ? ColorF(0xced5dc) : ColorF(0xffffff), ColorF(0x17c6a1), power);
                    box(x, top, w, h, 2, ColorF(0xc2c8ce));
                    box(x, top, w, h - 3 + 2 * power, 2, face);
                    if (pc == 0)
                        text(L"C" + std::to_wstring(key / 12 - 1), x - 1, top + h - 15, w + 2, 9,
                             ColorF(0x515c68), true, DWRITE_TEXT_ALIGNMENT_CENTER);
                } else if (pass && (base || power || notes[key - 22] || notes[key - 20])) {
                    x += pc == 1 || pc == 6 ? -1.1f : pc == 3 || pc == 10 ? 1.1f : 0.f;
                    box(x - 4.4f, top, 8.8f, 56, 1.8f, ColorF(0x0d1016));
                    box(x - 3.8f, top, 7.6f, 52 + 2 * power, 1.3f,
                        mix(ColorF(0x222831), ColorF(0x3de1be), power));
                    box(x - 3.2f, top + 50, 6.4f, 1, 0, ColorF(0x59616b));
                }
            }
        }
    }
};

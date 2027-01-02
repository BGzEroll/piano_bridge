#pragma once
#include "windows.hpp"
#include <d2d1.h>
#include <dwrite.h>
#include <dwmapi.h>
#include <map>
#include <windowsx.h>
using color = D2D1_COLOR_F;

using namespace D2D1;

struct palette {
    color bg, ink, muted, line, field, accent, hot, amber;
    void theme(bool dark) {
        auto pick = [&](int light, int night) { return ColorF(dark ? night : light); };
        bg = pick(0xf7f9fa, 0x171b21);
        ink = pick(0x181e27, 0xf4f6fa);
        muted = pick(0x667181, 0x9da8b7);
        line = pick(0xdce1e7, 0x343a43);
        field = pick(0xffffff, 0x232830);
        accent = pick(0x008675, 0x4bdec2);
        hot = pick(0xe9eef1, 0x303742);
        amber = pick(0xb56815, 0xf1b765);
    }
};
struct canvas : palette {
    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteFactory> write;
    ComPtr<ID2D1HwndRenderTarget> dc;
    ComPtr<ID2D1SolidColorBrush> brush;
    std::map<int, ComPtr<IDWriteTextFormat>> fonts;
    float scale = 1;
    void reset() {
        brush.Reset();
        dc.Reset();
        factory.Reset();
    }
    void prepare(HWND hwnd) {
        if (dc)
            return;
        if (!factory)
            check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()));
        if (!write)
            check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                      reinterpret_cast<IUnknown **>(write.GetAddressOf())));
        RECT r;
        GetClientRect(hwnd, &r);
        auto window = HwndRenderTargetProperties(hwnd, SizeU(r.right, r.bottom));
        auto props = RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_HARDWARE);
        props.dpiX = props.dpiY = scale * 96;
        if (FAILED(factory->CreateHwndRenderTarget(props, window, &dc))) {
            props.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
            check(factory->CreateHwndRenderTarget(props, window, &dc));
        }
        check(dc->CreateSolidColorBrush(ColorF(0, 0, 0), &brush));
        dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    }
    template <class Draw> void paint_window(HWND hwnd, color background, Draw draw) {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        if (IsWindowVisible(hwnd)) {
            try {
                prepare(hwnd);
                dc->BeginDraw();
                dc->Clear(background);
                draw();
                check(dc->EndDraw());
            } catch (HRESULT hr) {
                reset();
                if (hr == HRESULT(D2DERR_RECREATE_TARGET))
                    InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        EndPaint(hwnd, &ps);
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

    float text_width(const wstring &s, int size) {
        ComPtr<IDWriteTextLayout> layout;
        check(write->CreateTextLayout(s.c_str(), s.size(), font(size, false), 300, 30, &layout));
        DWRITE_TEXT_METRICS m;
        check(layout->GetMetrics(&m));
        return m.width;
    }
};

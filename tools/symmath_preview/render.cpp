// Optional Windows example. Pass the miculaext-scl2 fonts directory and output PNG path.
#include "latex.hpp"
#include <miculaext/latex_math.hpp>
#include <wincodec.h>
#include <wrl/client.h>
#include <cstdio>

using Microsoft::WRL::ComPtr;
static void check(HRESULT hr) {
    if (FAILED(hr)) throw hr;
}

static void render(const wchar_t* font_dir, const wchar_t* path) {
    using namespace scl2::sym;
    context ctx;
    auto x = symobject::variable("x");
    ctx.define_function("f", {x}, scl2::parse_latex(R"(x^2+\sin(x))"));
    auto call = ctx.function("f", {x});
    auto df = ctx.differentiate(call, x);
    auto point = constants::pi / 6;
    auto value = ctx.evaluate(df, {{x, point}});

    miculaext::MathFonts fonts;
    if (!fonts.Load(font_dir)) throw std::runtime_error("Cannot load math fonts");
    auto* device = micula::Device().d2dDevice;
    if (!device) throw std::runtime_error("Direct2D device unavailable");
    ComPtr<ID2D1DeviceContext> dc;
    check(device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc));
    ComPtr<ID2D1SolidColorBrush> brush;
    check(dc->CreateSolidColorBrush(D2D1::ColorF(0u), &brush));
    micula::Painter painter{dc.Get(), brush.Get()};
    ComPtr<ID2D1Bitmap1> target;
    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    check(dc->CreateBitmap(D2D1::SizeU(960, 456), nullptr, 0, &props, &target));
    dc->SetTarget(target.Get());
    dc->BeginDraw();
    dc->Clear(D2D1::ColorF(0xFAFBFD));
    dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    ComPtr<IDWriteFactory> dw;
    check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                              reinterpret_cast<IUnknown**>(dw.GetAddressOf())));
    auto label = [&](const wchar_t* text, float x0, float top, float size, UINT32 color) {
        ComPtr<IDWriteTextFormat> format;
        check(dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-US", &format));
        dc->DrawText(text, UINT32(wcslen(text)), format.Get(), {x0,top,940,456},
                     painter.Brush(D2D1::ColorF(color)));
    };
    auto formula = [&](std::string text, float left, float center, UINT32 color) {
        // This example emits only ASCII LaTeX commands.
        miculaext::MathView view(std::wstring(text.begin(), text.end()), &fonts, 37, true);
        if (view.HasError() || view.Box().w > 922 - left)
            throw std::runtime_error("Invalid or oversized formula: " + text);
        view.hasColor = true;
        view.color = D2D1::ColorF(color);
        view.rect = {left, center - 60, 922, center + 60};
        view.Paint(painter);
    };
    constexpr UINT32 navy = 0x152D48, teal = 0x006F66;
    painter.Fill({44, 35, 50, 57}, D2D1::ColorF(teal));
    label(L"SCL2   /   Symbolic mathematics", 64, 30, 21, navy);
    label(L"MICULA", 834, 34, 16, 0x637991);
    auto row = [&](float y, const wchar_t* title, std::string lhs, const symobject& rhs, UINT32 color) {
        label(title, 45, y - 13, 18, color);
        formula(lhs, 300, y, color);
        formula("=", 478, y, color);
        formula(scl2::latex_printer::render(rhs), 545, y, color);
    };
    painter.Fill({44, 83, 916, 84}, D2D1::ColorF(0xD1DCE6));
    painter.Fill({44, 191, 916, 192}, D2D1::ColorF(0xD1DCE6));
    painter.Fill({24, 300, 936, 432}, D2D1::ColorF(0xE2F4EF));
    row(137, L"Function", "f(x)", ctx.simplify(call), navy);
    row(246, L"Derivative", R"(f^{\prime}(x))", df, navy);
    row(366, L"Exact value", R"(f^{\prime}\left()" + scl2::latex_printer::render(point) + R"(\right))", value, teal);
    check(dc->EndDraw());
    dc->SetTarget(nullptr);

    ComPtr<IWICImagingFactory2> wic;
    check(CoCreateInstance(CLSID_WICImagingFactory2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
    ComPtr<IWICStream> stream;
    check(wic->CreateStream(&stream));
    check(stream->InitializeFromFilename(path, GENERIC_WRITE));
    ComPtr<IWICBitmapEncoder> png;
    check(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &png));
    check(png->Initialize(stream.Get(), WICBitmapEncoderNoCache));
    ComPtr<IWICBitmapFrameEncode> frame;
    check(png->CreateNewFrame(&frame, nullptr));
    check(frame->Initialize(nullptr));
    ComPtr<IWICImageEncoder> encoder;
    check(wic->CreateImageEncoder(device, &encoder));
    check(encoder->WriteFrame(target.Get(), frame.Get(), nullptr));
    check(frame->Commit());
    check(png->Commit());
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 2;
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(init)) return 1;
    int result = 1;
    try { render(argv[1], argv[2]); result = 0; }
    catch (HRESULT hr) { std::fprintf(stderr, "Rendering failed: 0x%08lx\n", hr); }
    catch (const std::exception& e) { std::fprintf(stderr, "%s\n", e.what()); }
    CoUninitialize();
    return result;
}

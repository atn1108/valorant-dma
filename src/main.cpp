#include <windows.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <thread>
#include <atomic>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "winmm.lib")

#include "game.h"
#include "kmbox.h"

namespace
{
constexpr const char* PROC_NAME = "VALORANT-Win64-Shipping.exe";
constexpr float PI_F = 3.14159265358979f;

struct Config
{
    int   aimKey       = VK_XBUTTON2;  // mouse5 on the CHEAT pc
    float aimFovPx     = 240.f;
    float smooth       = 0.30f;
    float countsPerDeg = 14.f;         // FILL: calibrate, see README
    bool  esp          = true;
    bool  skeleton     = true;
    bool  aimbot       = true;
    const char* kmboxPort = "\\\\.\\COM4"; // FILL: the KMBox port
};

Config cfg;
Dma g_dma;
Reader g_reader(g_dma);
KmBox g_km;

std::mutex g_mu;
Snapshot g_snap;
std::atomic<bool> g_running{true};
int  g_w = 1920;
int  g_h = 1080;
HWND g_hwnd = nullptr;

ID2D1Factory*          g_factory = nullptr;
ID2D1HwndRenderTarget* g_rt = nullptr;
IDWriteFactory*        g_dw = nullptr;
IDWriteTextFormat*     g_tf = nullptr;
ID2D1SolidColorBrush*  g_br = nullptr;

// ---------------------------------------------------------------- overlay

bool d2d_init()
{
    if (!g_factory &&
        FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_factory)))
        return false;

    if (!g_dw &&
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(&g_dw))))
        return false;

    if (!g_tf) {
        g_dw->CreateTextFormat(L"Consolas", nullptr,
                               DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                               DWRITE_FONT_STRETCH_NORMAL, 13.f, L"en-us", &g_tf);
        if (g_tf) {
            g_tf->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            g_tf->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        }
    }

    if (!g_rt) {
        const auto props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
        const auto hp = D2D1::HwndRenderTargetProperties(
            g_hwnd, D2D1::SizeU(static_cast<UINT32>(g_w), static_cast<UINT32>(g_h)));
        if (FAILED(g_factory->CreateHwndRenderTarget(props, hp, &g_rt)))
            return false;
    }

    if (!g_br && g_rt)
        g_rt->CreateSolidColorBrush(D2D1::ColorF(1.f, 1.f, 1.f), &g_br);

    return g_rt && g_br && g_tf;
}

void release_rt()
{
    if (g_rt) { g_rt->Release(); g_rt = nullptr; }
    if (g_br) { g_br->Release(); g_br = nullptr; }
}

HWND make_overlay()
{
    const HWND hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST |
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"STATIC", L"bench", WS_POPUP, 0, 0, g_w, g_h,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hwnd)
        return nullptr;

    // black is the transparent key; D2D clears to opaque black
    SetLayeredWindowAttributes(hwnd, RGB(0, 0, 0), 0, LWA_COLORKEY);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    return hwnd;
}

// ---------------------------------------------------------------- render

void draw_player(const Snapshot& s, const Player& p)
{
    if (!p.onScreen || p.name.empty())
        return;

    const bool ally = (s.localTeam >= 0 && p.team == s.localTeam);
    const D2D1::ColorF col = ally ? D2D1::ColorF(0.30f, 0.70f, 1.00f)
                                  : D2D1::ColorF(1.00f, 0.28f, 0.32f);

    const float top = p.head2d.y;
    const float bot = (p.lfoot2d.y > p.rfoot2d.y) ? p.lfoot2d.y : p.rfoot2d.y;
    const float h   = bot - top;
    if (h < 8.f || h > 3000.f)
        return;

    const float w = h * 0.45f;
    const float x = (p.head2d.x + p.pelvis2d.x) * 0.5f - w * 0.5f;

    g_br->SetColor(col);
    g_rt->DrawRectangle(D2D1::RectF(x - 1.f, top - 1.f, x + w + 1.f, bot + 1.f),
                        g_br, 1.2f);

    // health, capped at 100 for the bar
    const float hp = (p.health < 100.f) ? p.health : 100.f;
    const float hh = h * hp / 100.f;
    g_br->SetColor(D2D1::ColorF(0.20f, 0.85f, 0.30f));
    g_rt->FillRectangle(D2D1::RectF(x - 5.f, bot - hh, x - 2.5f, bot), g_br);

    if (cfg.skeleton) {
        auto line = [&](const Vec2& a, const Vec2& b) {
            g_rt->DrawLine(D2D1::Point2F(a.x, a.y), D2D1::Point2F(b.x, b.y),
                           g_br, 1.0f);
        };
        g_br->SetColor(D2D1::ColorF(col.r, col.g, col.b, 0.55f));
        line(p.head2d, p.neck2d);
        line(p.neck2d, p.pelvis2d);
        line(p.neck2d, p.lhand2d);
        line(p.neck2d, p.rhand2d);
        line(p.pelvis2d, p.lfoot2d);
        line(p.pelvis2d, p.rfoot2d);
    }

    // name + distance
    wchar_t wname[64]{};
    for (size_t i = 0; i < p.name.size() && i < 63; ++i)
        wname[i] = static_cast<wchar_t>(static_cast<unsigned char>(p.name[i]));

    const float dx = p.head.x - s.cam.loc.x;
    const float dy = p.head.y - s.cam.loc.y;
    const float dz = p.head.z - s.cam.loc.z;
    const int meters = static_cast<int>(std::sqrt(dx * dx + dy * dy + dz * dz) / 100.f);

    wchar_t label[96]{};
    swprintf_s(label, L"%s  %dm", wname, meters);

    g_br->SetColor(D2D1::ColorF(1.f, 1.f, 1.f));
    g_rt->DrawText(label, static_cast<UINT32>(wcslen(label)), g_tf,
                   D2D1::RectF(x - 2.f, top - 18.f, x + 240.f, top - 2.f), g_br);
}

HRESULT draw_frame(const Snapshot& s)
{
    if (!g_rt)
        return E_FAIL;

    g_rt->BeginDraw();
    g_rt->Clear(D2D1::ColorF(0.f, 0.f, 0.f, 1.f));

    if (cfg.esp && s.valid) {
        for (const auto& p : s.players)
            draw_player(s, p);
    }

    return g_rt->EndDraw();
}

// ---------------------------------------------------------------- threads

void reader_loop()
{
    while (g_running) {
        Snapshot cur;
        g_reader.update(cur, g_w, g_h);
        {
            std::lock_guard<std::mutex> lk(g_mu);
            g_snap = std::move(cur);
        }
        Sleep(1);
    }
}

void aim_loop()
{
    while (g_running) {
        Sleep(1);
        if (!(GetAsyncKeyState(cfg.aimKey) & 0x8000))
            continue;

        Snapshot s;
        {
            std::lock_guard<std::mutex> lk(g_mu);
            s = g_snap;
        }
        if (!s.valid || !s.cam.valid)
            continue;

        const float cx = g_w * 0.5f;
        const float cy = g_h * 0.5f;

        const Player* best = nullptr;
        float bestDist = cfg.aimFovPx;

        for (const auto& p : s.players) {
            if (!p.onScreen || p.health <= 0.f)
                continue;
            if (s.localTeam >= 0 && p.team == s.localTeam)
                continue;
            const float dx = p.head2d.x - cx;
            const float dy = p.head2d.y - cy;
            const float d  = std::sqrt(dx * dx + dy * dy);
            if (d < bestDist) {
                bestDist = d;
                best = &p;
            }
        }

        if (!best)
            continue;

        // pixels -> degrees -> mouse counts
        const float degX = (best->head2d.x - cx) * s.cam.fov / static_cast<float>(g_w);
        const float degY = (best->head2d.y - cy) * s.cam.fov / static_cast<float>(g_w);

        const int mx = static_cast<int>(std::lround(degX * cfg.countsPerDeg * cfg.smooth));
        const int my = static_cast<int>(std::lround(degY * cfg.countsPerDeg * cfg.smooth));

        if (mx || my)
            g_km.move(mx, my);
    }
}

} // namespace

int main()
{
    SetProcessDPIAware();
    timeBeginPeriod(1);

    g_w = GetSystemMetrics(SM_CXSCREEN);
    g_h = GetSystemMetrics(SM_CYSCREEN);

    const char* envDevice = nullptr;
    size_t envLen = 0;
    _dupenv_s(const_cast<char**>(&envDevice), &envLen, "VAL_DEVICE");
    const char* device = envDevice ? envDevice : "FPGA";
    const std::vector<const char*> args = { "val_dma", "-device", device };

    if (!g_dma.open(args)) {
        std::printf("[dma] VMMDLL_Initialize failed (device=%s)\n", device);
        return 1;
    }
    if (!g_dma.attach(PROC_NAME)) {
        std::printf("[dma] attach failed: %s not found\n", PROC_NAME);
        return 1;
    }
    std::printf("[dma] pid=%lu base=0x%llx\n",
                g_dma.pid(), static_cast<unsigned long long>(g_dma.base()));

    if (g_km.open(cfg.kmboxPort))
        std::printf("[kmbox] open %s\n", cfg.kmboxPort);
    else
        std::printf("[kmbox] not open at %s - aim disabled\n", cfg.kmboxPort);

    g_hwnd = make_overlay();
    if (!g_hwnd || !d2d_init()) {
        std::printf("[esp] overlay init failed\n");
        return 1;
    }

    std::thread t_reader(reader_loop);
    std::thread t_aim(aim_loop);

    while (g_running) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT)
                g_running = false;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        Snapshot s;
        {
            std::lock_guard<std::mutex> lk(g_mu);
            s = g_snap;
        }

        const HRESULT hr = draw_frame(s);
        if (hr == D2DERR_RECREATE_TARGET) {
            release_rt();
            d2d_init();
        }

        Sleep(1);
    }

    g_running = false;
    if (t_reader.joinable()) t_reader.join();
    if (t_aim.joinable())    t_aim.join();

    release_rt();
    g_km.close();
    g_dma.close();
    timeEndPeriod(1);
    return 0;
}

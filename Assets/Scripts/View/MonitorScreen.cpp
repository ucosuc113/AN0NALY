#include "../Services/ViewTravel.h"
#include "MonitorScreen.h"
#include "Engine/Scene/SceneTransform.h"
#include "../Services/Views.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"

#include "../Services/Sfx.h"

#include "../Services/MeshPoints.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Text.h"
#include "Engine/UI/PixelFont.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace strace;

namespace anomaly {

namespace {

constexpr float kAnimHz = 15.0f;

uint32_t Hash(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 73856093u ^ b * 19349663u ^ c * 83492791u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}

namespace nullpoint {

constexpr float kSeconds = 3.2f;
constexpr float kShortStart = 2.2f;

const UiColor kAmber = UiColor::Rgb(1.0f, 0.66f, 0.12f);
const UiColor kBright = UiColor::Rgb(1.0f, 0.85f, 0.55f);
const UiColor kShade = UiColor::Rgb(0.55f, 0.36f, 0.07f);
const UiColor kFaint = UiColor::Rgb(0.22f, 0.14f, 0.03f);
const UiColor kInk = UiColor::Rgb(0.015f, 0.008f, 0.0f);

void Fill(UiDrawList& ui, int x, int y, int w, int h, const UiColor& color) {
    if (w <= 0 || h <= 0) return;
    ui.AddRect(UiRect{static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h)}, color);
}

void Say(UiDrawList& ui, int x, int y, const std::string& text, const UiColor& color, float typed = 1.0f, int scale = 1) {
    if (typed <= 0.0f) return;
    const size_t n = static_cast<size_t>(std::ceil(static_cast<float>(text.size()) * std::min(typed, 1.0f)));
    ui.AddText(static_cast<float>(x), static_cast<float>(y), text.substr(0, n), color, scale);
}

float Span(float t, float from, float length) { return std::clamp((t - from) / length, 0.0f, 1.0f); }

void Mark(UiDrawList& ui, int cx, int cy, int radius, float built, int frame) {
    constexpr int kCell = 2;
    for (int gy = -radius * 2; gy < radius * 2; gy += kCell) {
        for (int gx = -radius * 2; gx < radius * 2; gx += kCell) {
            const float x = static_cast<float>(gx) + 1.0f;
            const float y = static_cast<float>(gy) + 1.0f;
            const float d = std::hypot(x, y);
            const float along = (x - y) * 0.7071f;
            const float across = std::fabs(x + y) * 0.7071f;
            const bool slash = across < 2.2f && std::fabs(along) < radius * 1.55f;
            const bool ring = std::fabs(d - radius) < 2.6f && across > 4.6f;
            const bool core = d < radius * 0.22f && across > 4.6f;
            if (!slash && !ring && !core) continue;
            const float born = static_cast<float>(Hash(static_cast<uint32_t>(gx + 512), static_cast<uint32_t>(gy + 512), 7u) % 1000u) / 1000.0f;
            if (born > built) continue;
            const bool fresh = built - born < 0.12f && built < 1.0f;
            const bool flicker = Hash(static_cast<uint32_t>(gx + 512), static_cast<uint32_t>(frame), static_cast<uint32_t>(gy + 512)) % 61u == 0u;
            Fill(ui, cx + gx, cy + gy, kCell, kCell, fresh ? kBright : slash ? kBright : flicker ? kShade : kAmber);
        }
    }
}

void Post(UiDrawList& ui, int w, int h, float t) {
    static const char* const kLine[] = {"NULLPOINT BIOS V2.07", "CPU 68030 25MHZ", "MEM", "> MOUNT /DEV/CORE0", "> LOAD SINGULARITY.SYS"};
    const int step = std::max(9, std::min(12, (h - 20) / 6));
    const int left = 6;
    for (int i = 0; i < 5; ++i) {
        const float at = 0.18f + static_cast<float>(i) * 0.16f;
        if (t < at) break;
        std::string line = kLine[i];
        if (i == 2) {
            char buffer[24];
            std::snprintf(buffer, sizeof buffer, "MEM %05dK", static_cast<int>(4096.0f * Span(t, at, 0.3f)));
            line = buffer;
        }
        const int y = 8 + i * step;
        Say(ui, left, y, line, i == 0 ? kBright : kAmber, Span(t, at, 0.12f));
        if (i > 0 && i < 4 && t > at + 0.2f && w >= 150) Say(ui, w - 18, y, "OK", kBright);
    }
    const int y = 8 + 5 * step;
    if (y + 7 < h && static_cast<int>(t * 8.0f) % 2 == 0) Fill(ui, left, y, 5, 7, kAmber);
}

void Logo(UiDrawList& ui, int w, int h, float t) {
    const std::string name = "NULLPOINT";
    const int scale = w >= 230 && h >= 130 ? 3 : w >= 120 ? 2 : 1;
    const int nameWidth = MeasureTextWidth(name, scale);
    const int radius = std::max(8, std::min((h - 7 * scale - 28) / 3, 28));
    const int block = radius * 2 + 8 + 7 * scale + 11;
    const int top = std::max(2, (h - block) / 2);
    const float local = t - 1.05f;
    Mark(ui, w / 2, top + radius + 2, radius, Span(local, 0.0f, 0.55f), static_cast<int>(t * 15.0f));
    const int y = top + radius * 2 + 9;
    const int shown = static_cast<int>(name.size() * Span(local, 0.3f, 0.35f));
    const int x = (w - nameWidth) / 2;
    Say(ui, x, y, name.substr(0, static_cast<size_t>(shown)), kAmber, 1.0f, scale);
    if (shown < static_cast<int>(name.size()) && local > 0.3f) Fill(ui, x + shown * 6 * scale, y, 5 * scale, 7 * scale, kBright);
    const std::string sub = "S Y S T E M S";
    const int subY = y + 7 * scale + 4;
    const float rule = Span(local, 0.62f, 0.25f);
    const int side = (nameWidth - MeasureTextWidth(sub, 1)) / 2 - 4;
    Say(ui, (w - MeasureTextWidth(sub, 1)) / 2, subY, sub, kShade, rule);
    Fill(ui, x, subY + 3, static_cast<int>(side * rule), 1, kShade);
    Fill(ui, x + nameWidth - static_cast<int>(side * rule), subY + 3, static_cast<int>(side * rule), 1, kShade);
}

void Load(UiDrawList& ui, int w, int h, float t, const std::string& title) {
    const float local = t - kShortStart;
    Fill(ui, 0, 0, w, 11, kAmber);
    Say(ui, 4, 2, "NULLPOINT", kInk);
    if (w >= 130) Say(ui, w - 4 - MeasureTextWidth("AN0MALY", 1), 2, "AN0MALY", kInk);
    Say(ui, (w - MeasureTextWidth(title, 1)) / 2, 17, title, kBright, Span(local, 0.0f, 0.2f));

    static const char* const kCheck[] = {"SENSOR LINK", "PHASE LOCK", "CONTAINMENT", "TELEMETRY", "GRAVITY WELL", "INTERLOCKS"};
    const int rows = std::clamp((h - 62) / 10, 0, 6);
    const int width = std::min(w - 20, 160);
    const int left = (w - width) / 2;
    for (int i = 0; i < rows; ++i) {
        const float at = 0.1f + static_cast<float>(i) * 0.5f / static_cast<float>(std::max(rows, 1));
        if (local < at) break;
        const int y = 30 + i * 10;
        Say(ui, left, y, kCheck[i], kAmber);
        for (int x = left + MeasureTextWidth(kCheck[i], 1) + 4; x < left + width - 18; x += 4) Fill(ui, x, y + 5, 1, 1, kShade);
        if (local > at + 0.1f) Say(ui, left + width - 11, y, "OK", kBright);
    }

    const float progress = Span(local, 0.05f, 0.7f);
    const int cells = std::max(8, width / 7);
    const int barY = h - 24;
    for (int i = 0; i < cells; ++i) {
        const bool on = static_cast<float>(i) < progress * static_cast<float>(cells);
        Fill(ui, left + i * width / cells, barY, width / cells - 1, 7, on ? kAmber : kFaint);
    }
    const bool ready = progress >= 1.0f;
    const std::string status = ready ? "SYSTEM READY." : "LOADING " + std::to_string(static_cast<int>(progress * 100.0f)) + "%";
    const int sx = (w - MeasureTextWidth(status, 1)) / 2;
    Say(ui, sx, h - 12, status, ready ? kBright : kAmber);
    if (ready && static_cast<int>(t * 6.0f) % 2 == 0) Fill(ui, sx + MeasureTextWidth(status, 1) + 3, h - 12, 5, 7, kBright);
}

void Draw(UiDrawList& ui, int w, int h, float t, const std::string& title) {
    Fill(ui, 0, 0, w, h, kInk);
    if (t < 0.18f) {
        const int length = static_cast<int>(w * Span(t, 0.0f, 0.1f));
        const int thick = std::max(1, static_cast<int>(h * Span(t, 0.08f, 0.1f)));
        Fill(ui, (w - length) / 2, (h - thick) / 2, length, thick, t < 0.1f ? kBright : kShade);
        return;
    }
    if (t < 1.05f) {
        Post(ui, w, h, t);
    } else if (t < kShortStart) {
        Logo(ui, w, h, t);
    } else {
        Load(ui, w, h, t, title);
    }

    for (const float cut : {1.02f, kShortStart - 0.05f}) {
        if (t < cut || t > cut + 0.1f) continue;
        const uint32_t frame = static_cast<uint32_t>(t * 30.0f);
        for (uint32_t i = 0; i < 6; ++i) {
            const int y = static_cast<int>(Hash(frame, i, 3u) % static_cast<uint32_t>(std::max(h, 1)));
            const int x = static_cast<int>(Hash(frame, i, 5u) % static_cast<uint32_t>(std::max(w / 2, 1)));
            Fill(ui, x, y, w / 2, 1 + static_cast<int>(i % 3u), i % 2u ? kShade : kAmber);
        }
    }
    const int sweep = static_cast<int>(t * 90.0f) % (h + 24) - 12;
    Fill(ui, 0, sweep, w, 6, UiColor{kAmber.r, kAmber.g, kAmber.b, 0.07f});
    for (int y = 1; y < h; y += 3) Fill(ui, 0, y, w, 1, UiColor{0.0f, 0.0f, 0.0f, 0.22f});
}

}

}

const UiColor MonitorScreen::kBg = UiColor::Rgb(0.0f, 0.0f, 0.0f);
const UiColor MonitorScreen::kFrame = UiColor::Rgb(0.55f, 0.5f, 0.85f);
const UiColor MonitorScreen::kTitle = UiColor::Rgb(0.72f, 0.68f, 0.95f);
const UiColor MonitorScreen::kValue = UiColor::Rgb(0.96f, 0.95f, 0.92f);
const UiColor MonitorScreen::kDim = UiColor::Rgb(0.42f, 0.42f, 0.48f);
const UiColor MonitorScreen::kAccent = UiColor::Rgb(1.0f, 0.52f, 0.14f);
const UiColor MonitorScreen::kWarn = UiColor::Rgb(1.0f, 0.25f, 0.2f);
const UiColor MonitorScreen::kOk = UiColor::Rgb(0.45f, 1.0f, 0.55f);
const UiColor MonitorScreen::kLateral = UiColor::Rgb(0.35f, 0.68f, 1.0f);
const UiColor MonitorScreen::kDiagonal = UiColor::Rgb(0.78f, 0.45f, 1.0f);
const UiColor MonitorScreen::kHot = UiColor::Rgb(1.0f, 0.3f, 0.25f);
const UiColor MonitorScreen::kCool = UiColor::Rgb(0.35f, 0.95f, 1.0f);

int MonitorScreen::ScreenSubmesh() const { return ScreenQuadSubmesh(*gameObject); }

void MonitorScreen::OnStart() {
    m_screen = Screens::Create(ScreenName(), Width(), Height());
    if (m_screen == kNoScreen) return;
    Screens::SetClearColor(m_screen, kBg);

    // El cristal de la malla, no la malla entera: un monitor es la carcasa y
    // dentro un quad de dos triangulos (ver Services/MeshPoints.h).
    m_submesh = ScreenSubmesh();
    if (m_submesh < 0) {
        Log::Warn(L"[r2] " + Utf8ToWide(ScreenName()) +
                  L": no se encontro el cristal en la malla; la pantalla va a la malla entera");
    }
    Screens::Show(m_screen, gameObject, m_submesh);

    // APAGADA. La enciende la secuencia de la fase 1, una tras otra y con
    // 0,45 s entre medio - ese escalonado es la mitad del efecto de la sala
    // despertando, y se pierde entero si cada monitor se enciende solo.
    Monitors::Register(gameObject, this);
    if (IsMain()) {
        GameWorld::Register(gameObject, this);
        m_mainViewPending = true; // la camara del juego puede no existir aun
    }
}

void MonitorScreen::OnDestroy() {
    if (IsMain()) GameWorld::Unregister(gameObject);
    Monitors::Unregister(gameObject);
    Screens::Hide(gameObject);
}


void MonitorScreen::PowerOn() {

    Screens::Show(m_screen, gameObject, m_submesh);
    Sfx::Play("monitor_on", 0.0f, Sfx::Rand(0.95f, 1.05f));

    m_state = State::Boot;
    m_bootT = IsMain() ? 0.0f : nullpoint::kShortStart;
}

void MonitorScreen::PowerOff() {
    m_state = State::Off;
    // Una partida nueva empieza con las pantallas sanas: `AllOff` es lo que la
    // direccion llama al arrancar, y el fallo es de la partida anterior.
    m_failed = false;
    m_glitch = 0.0f;
}

float MonitorScreen::AnimTime() const { return std::floor(m_time * kAnimHz) / kAnimHz; }

bool MonitorScreen::InteractEnabled() const {
    return IsMain() && !Views::Cinematic() && Views::Current() == "Room" && Views::Has(ScreenName());
}

void MonitorScreen::OnClicked(const RaycastHit&) {
    if (InteractEnabled()) view_travel::Go(ScreenName());
}


void MonitorScreen::RegisterMainView() {
    const GameObject* camera = FindActiveCamera(SceneService::Roots());
    SurfacePlane plane;
    if (!camera || !camera->camera || m_submesh < 0 || !SubmeshPlaneWorld(*gameObject, m_submesh, plane)) return;
    m_mainViewPending = false;

    const DirectX::XMMATRIX world = ComputeWorldMatrix(*camera);
    DirectX::XMFLOAT3 cam;
    DirectX::XMStoreFloat3(&cam, world.r[3]);
    const DirectX::XMFLOAT3 c = plane.center, u = plane.up;
    DirectX::XMFLOAT3 n = plane.normal;
    if (n.x * (cam.x - c.x) + n.y * (cam.y - c.y) + n.z * (cam.z - c.z) < 0.0f) n = {-n.x, -n.y, -n.z};

    const float tanHalf = std::tan(camera->camera->fovYDegrees * 0.5f * 3.14159265f / 180.0f);
    const float dist = 180.0f * plane.width / (static_cast<float>(Width()) * 2.0f * tanHalf);
    const float raise = 8.0f * plane.width / static_cast<float>(Width());
    const DirectX::XMFLOAT3 eye{c.x + n.x * dist - u.x * raise, c.y + n.y * dist - u.y * raise,
                                c.z + n.z * dist - u.z * raise};
    Views::Register(ScreenName(), eye, {eye.x - n.x, eye.y - n.y, eye.z - n.z}, "Room");
}

void MonitorScreen::OnUpdate(float deltaTime) {
    if (m_mainViewPending) RegisterMainView();
    if (m_state == State::Off) return;
    if (m_screen == kNoScreen) return;

    m_time += deltaTime;
    if (m_state == State::Boot) {
        m_bootT += deltaTime;
        if (m_bootT >= nullpoint::kSeconds) m_state = State::Live;
    }

    if (m_glitch > 0.0f) m_glitch = std::max(m_glitch - deltaTime * 1.2f, 0.0f);

    UiDrawList& ui = Screens::Frame(m_screen);
    if (m_state == State::Boot) {
        DrawBoot(ui);
    } else if (m_failed) {
        DrawError(ui);
    } else {
        DrawLive(ui);
    }
    if (m_glitch > 0.0f) DrawGlitch(ui);
}

void MonitorScreen::DrawError(UiDrawList& ui) {
    const int w = Width();
    const int h = Height();
    const float t = AnimTime();
    unsigned seed = static_cast<unsigned>(t * 15.0f) * 2654435761u + static_cast<unsigned>(w);
    auto rnd = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 8;
    };
    for (int i = 0; i < 60; ++i) {
        const float a = 0.05f + 0.25f * static_cast<float>(rnd() % 1000) / 1000.0f;
        ui.AddRect(UiRect{static_cast<float>(rnd() % std::max(w, 1)), static_cast<float>(rnd() % std::max(h, 1)),
                          static_cast<float>(1 + rnd() % 4), 1.0f},
                   UiColor{kWarn.r, kWarn.g, kWarn.b, a});
    }
    const bool on = std::fmod(m_time, 0.8f) < 0.5f;
    const UiColor red = on ? kWarn : UiColor{kWarn.r, kWarn.g, kWarn.b, 0.35f};
    Frame(ui, ScreenRect{3, 3, w - 6, h - 6}, red);
    Frame(ui, ScreenRect{5, 5, w - 10, h - 10}, UiColor{kWarn.r, kWarn.g, kWarn.b, 0.3f});
    const int y = h / 2 - 22;
    WarningCentered(ui, "SYSTEM FAILURE", y, red);
    TextCentered(ui, "ERROR", y + 10, red, 2);
    TextCentered(ui, std::string(BootTitle()) + " // NO DATA", y + 28, kValue);
    const unsigned tick = static_cast<unsigned>(m_time * 3.0f);
    unsigned code = 2166136261u;
    for (const char* c = BootTitle(); *c; ++c) code = (code ^ static_cast<unsigned char>(*c)) * 16777619u;
    code = ((code ^ tick) * 16777619u) & 0xFFFFu;
    char buf[40];
    std::snprintf(buf, sizeof buf, "ERR 0x%04X  CORE BREACH", code);
    TextCentered(ui, buf, y + 38, kDim);
    if (static_cast<int>(m_time * 2.0f) % 2 == 0) TextCentered(ui, "_", y + 46, kWarn);
}

void MonitorScreen::DrawGlitch(UiDrawList& ui) {
    const float w = static_cast<float>(Width());
    const int h = Height();
    const UiColor colors[] = {kWarn, kTitle, kValue, kBg, kBg};
    unsigned seed = static_cast<unsigned>(m_time * 60.0f) * 2246822519u + 7u;
    auto rnd = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 8;
    };
    const int bands = static_cast<int>(4.0f + 16.0f * m_glitch);
    for (int i = 0; i < bands; ++i) {
        const float y = static_cast<float>(rnd() % std::max(h, 1));
        const float band = static_cast<float>(1 + rnd() % static_cast<unsigned>(2.0f + 8.0f * m_glitch));
        const float shift = (static_cast<float>(rnd() % 2000) / 1000.0f - 1.0f) * 16.0f * m_glitch;
        UiColor c = colors[rnd() % 5];
        c.a = 0.3f + 0.55f * static_cast<float>(rnd() % 1000) / 1000.0f;
        ui.AddRect(UiRect{shift, y, w, band}, c);
    }
    if (m_glitch > 0.6f && rnd() % 10 < 4) ui.AddRect(UiRect{0.0f, 0.0f, w, static_cast<float>(h)}, UiColor{1.0f, 1.0f, 1.0f, 0.12f});
}

void MonitorScreen::DrawBoot(UiDrawList& ui) {
    nullpoint::Draw(ui, Width(), Height(), m_bootT, BootTitle());
}


void MonitorScreen::Text(UiDrawList& ui, const std::string& text, int x, int y, const UiColor& color,
                         int scale) const {
    ui.AddText(static_cast<float>(x), static_cast<float>(y), text, color, scale);
}

int MonitorScreen::TextWidth(const std::string& text, int scale) const {
    return MeasureTextWidth(text, scale);
}

void MonitorScreen::TextCentered(UiDrawList& ui, const std::string& text, int y, const UiColor& color,
                                 int scale) const {
    Text(ui, text, (Width() - TextWidth(text, scale)) / 2, y, color, scale);
}

void MonitorScreen::TextRight(UiDrawList& ui, const std::string& text, int right, int y,
                              const UiColor& color, int scale) const {
    Text(ui, text, right - TextWidth(text, scale), y, color, scale);
}

void MonitorScreen::Frame(UiDrawList& ui, const ScreenRect& r, const UiColor& color) const {
    const float x = static_cast<float>(r.x);
    const float y = static_cast<float>(r.y);
    const float w = static_cast<float>(r.w);
    const float h = static_cast<float>(r.h);
    ui.AddRect(UiRect{x, y, w, 1.0f}, color);
    ui.AddRect(UiRect{x, y + h - 1.0f, w, 1.0f}, color);
    ui.AddRect(UiRect{x, y, 1.0f, h}, color);
    ui.AddRect(UiRect{x + w - 1.0f, y, 1.0f, h}, color);
}

ScreenRect MonitorScreen::PanelBox(UiDrawList& ui, const ScreenRect& r, const std::string& title) const {
    return PanelBox(ui, r, title, kFrame);
}

ScreenRect MonitorScreen::PanelBox(UiDrawList& ui, const ScreenRect& r, const std::string& title,
                                   const UiColor& frameColor) const {
    Frame(ui, r, frameColor);
    if (title.empty()) return ScreenRect{r.x + 3, r.y + 3, r.w - 6, r.h - 6};
    Text(ui, title, r.x + 3, r.y + 2, kTitle);
    return ScreenRect{r.x + 3, r.y + 11, r.w - 6, r.h - 13};
}

void MonitorScreen::WarningCentered(UiDrawList& ui, const std::string& text, int y,
                                    const UiColor& color) const {
    constexpr int kSign = 7;
    constexpr int kGap = 4;
    const int tw = TextWidth(text);
    const int total = kSign + kGap + tw + kGap + kSign;
    const int x = (Width() - total) / 2;
    auto sign = [&](int sx) {
        const float fx = static_cast<float>(sx);
        const float fy = static_cast<float>(y + 1);
        ui.AddRect(UiRect{fx + 3.0f, fy, 1.0f, 1.0f}, color);
        ui.AddRect(UiRect{fx + 2.0f, fy + 1.0f, 3.0f, 1.0f}, color);
        ui.AddRect(UiRect{fx + 1.0f, fy + 2.0f, 2.0f, 1.0f}, color);
        ui.AddRect(UiRect{fx + 4.0f, fy + 2.0f, 2.0f, 1.0f}, color);
        ui.AddRect(UiRect{fx, fy + 3.0f, 2.0f, 1.0f}, color);
        ui.AddRect(UiRect{fx + 5.0f, fy + 3.0f, 2.0f, 1.0f}, color);
        ui.AddRect(UiRect{fx, fy + 4.0f, 7.0f, 1.0f}, color);
        ui.AddRect(UiRect{fx + 3.0f, fy + 2.0f, 1.0f, 1.0f}, kBg);
    };
    sign(x);
    Text(ui, text, x + kSign + kGap, y, color);
    sign(x + kSign + kGap + tw + kGap);
}

void MonitorScreen::Row(UiDrawList& ui, const std::string& label, const std::string& value, int x, int y,
                        int width) const {
    Row(ui, label, value, x, y, width, kValue);
}

void MonitorScreen::Row(UiDrawList& ui, const std::string& label, const std::string& value, int x, int y,
                        int width, const UiColor& color) const {
    Text(ui, label, x, y, kDim);
    TextRight(ui, value, x + width, y, color);
}

void MonitorScreen::Circle(UiDrawList& ui, float cx, float cy, float radius,
                           const UiColor& color) const {
    constexpr int kSegments = 16;
    constexpr float kTau = 6.28318530717958647692f;
    float px = cx + radius;
    float py = cy;
    for (int i = 1; i <= kSegments; ++i) {
        const float a = kTau * static_cast<float>(i) / static_cast<float>(kSegments);
        const float x = cx + std::cos(a) * radius;
        const float y = cy + std::sin(a) * radius;
        ui.AddLine(std::floor(px + 0.5f), std::floor(py + 0.5f), std::floor(x + 0.5f),
                   std::floor(y + 0.5f), color, 1.0f);
        px = x;
        py = y;
    }
}

void MonitorScreen::Ellipse(UiDrawList& ui, float cx, float cy, float rx, float ry,
                            const UiColor& color) const {

    constexpr int kSegments = 48;
    constexpr float kTau = 6.28318530717958647692f;
    float px = cx + rx;
    float py = cy;
    for (int i = 1; i <= kSegments; ++i) {
        const float a = kTau * static_cast<float>(i) / static_cast<float>(kSegments);
        const float x = cx + std::cos(a) * rx;
        const float y = cy + std::sin(a) * ry;
        ui.AddLine(std::floor(px + 0.5f), std::floor(py + 0.5f), std::floor(x + 0.5f),
                   std::floor(y + 0.5f), color, 1.0f);
        px = x;
        py = y;
    }
}

void MonitorScreen::EllipseDashed(UiDrawList& ui, float cx, float cy, float rx, float ry,
                                  const UiColor& color) const {
    constexpr int kDots = 24;
    constexpr float kTau = 6.28318530717958647692f;
    for (int i = 0; i < kDots; ++i) {
        const float a = kTau * static_cast<float>(i) / static_cast<float>(kDots);
        ui.AddRect(UiRect{std::floor(cx + std::cos(a) * rx + 0.5f),
                          std::floor(cy + std::sin(a) * ry + 0.5f), 1.0f, 1.0f},
                   color);
    }
}

void MonitorScreen::Line(UiDrawList& ui, float x0, float y0, float x1, float y1,
                         const UiColor& color) const {
    ui.AddLine(std::floor(x0 + 0.5f), std::floor(y0 + 0.5f), std::floor(x1 + 0.5f),
               std::floor(y1 + 0.5f), color, 1.0f);
}

void MonitorScreen::NoSignal(UiDrawList& ui, const ScreenRect& r) const {
    if (r.w <= 0 || r.h <= 0) return;

    const uint32_t seed = static_cast<uint32_t>(AnimTime() * 12.0f);
    const UiColor noise = kDim.WithAlpha(0.6f);
    for (uint32_t i = 0; i < 40; ++i) {
        const uint32_t h = Hash(seed, i, static_cast<uint32_t>(r.x));
        const float px = static_cast<float>(r.x + static_cast<int>(h % static_cast<uint32_t>(r.w)));
        const float py = static_cast<float>(r.y + static_cast<int>((h >> 8) % static_cast<uint32_t>(r.h)));
        ui.AddRect(UiRect{px, py, 1.0f, 1.0f}, noise);
    }

    if (std::fmod(AnimTime(), 1.2f) >= 0.85f) return;
    const std::string text = "NO SIGNAL";
    const int tw = TextWidth(text);
    const int cx = r.x + (r.w - tw) / 2;
    const int cy = r.y + (r.h - 7) / 2;
    ui.AddRect(UiRect{static_cast<float>(cx - 2), static_cast<float>(cy - 2),
                      static_cast<float>(tw + 4), 11.0f},
               kBg);
    Text(ui, text, cx, cy, UiColor{kWarn.r * 0.8f, kWarn.g * 0.8f, kWarn.b * 0.8f, kWarn.a});
}

std::string MonitorScreen::Short(float value) {
    struct Unit {
        float scale;
        const char* suffix;
    };
    static const Unit kUnits[] = {{1e12f, "T"}, {1e9f, "G"}, {1e6f, "M"}, {1e4f, "K"}};

    char buffer[32];
    const float magnitude = std::fabs(value);
    for (const Unit& unit : kUnits) {
        if (magnitude < unit.scale) continue;
        const float scaled = value / unit.scale;
        if (std::fabs(scaled) < 100.0f) {
            std::snprintf(buffer, sizeof(buffer), "%.1f%s", static_cast<double>(scaled), unit.suffix);
        } else {
            std::snprintf(buffer, sizeof(buffer), "%d%s",
                          static_cast<int>(std::lround(scaled)), unit.suffix);
        }
        return buffer;
    }
    std::snprintf(buffer, sizeof(buffer), "%d", static_cast<int>(std::lround(value)));
    return buffer;
}

std::string MonitorScreen::Int(float value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%d", static_cast<int>(value));
    return buffer;
}

std::string MonitorScreen::Percent(float value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.0f%%", static_cast<double>(value));
    return buffer;
}

}

#include "HudOverlays.h"
#include "SafeArea.h"
#include "Accent.h"
#include "../Data/MapButtonBitmap.h"

#include "GameFlow.h"
#include "GhostFrame.h"
#include "MeshPoints.h"
#include "Pointer.h"
#include "Sfx.h"
#include "SplitView.h"
#include "ViewTravel.h"
#include "Views.h"

#include "Engine/Input/InputService.h"
#include "Engine/Project.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiService.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace strace;

namespace anomaly {

namespace {

const UiColor& kAccent = anomaly::accent::Slot();

UiColor Alpha(const UiColor& c, float a) { return UiColor{c.r, c.g, c.b, c.a * a}; }
UiColor Mix(const UiColor& a, const UiColor& b, float t) {
    return UiColor{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

struct OutlineState {
    const GameObject* target = nullptr; // lo que se esta dibujando (puede estar apagandose)
    float amount = 0.0f;
};

struct BarState {
    float reveal = 0.0f;
    float hover = 0.0f;
    float flash = 0.0f;
    float time = 0.0f;
    bool holding = false;
    bool over = false;
};

} // namespace

void DrawHoverOutline(GameObject& owner, float dt) {
    static OutlineState state;
    const GameObject* hovered =
        GameFlow::Paused() || Views::Cinematic() || view_travel::Busy() ? nullptr : Pointer::Hovered();
    DirectX::XMFLOAT3 lo{}, hi{};
    while (hovered && !(hovered->primitive == PrimitiveType::Cube && hovered->meshPath.empty()) &&
           !SubtreeBoundsWorld(*hovered, lo, hi))
        hovered = hovered->parent;
    for (const GameObject* node = hovered; node; node = node->parent) {
        if (node->name == "StaticBody3D") hovered = nullptr;
    }
    if (hovered && hovered->name == Views::Current()) hovered = nullptr;

    if (hovered && hovered != state.target) {
        state.target = hovered;
        state.amount = 0.0f;
    }
    state.amount = hovered ? std::min(state.amount + dt / 0.2f, 1.0f) : std::max(state.amount - dt / 0.16f, 0.0f);
    if (state.amount <= 0.0f) state.target = nullptr;
    const float x = state.amount - 1.0f;
    const float back = 1.0f + 2.7f * x * x * x + 1.7f * x * x;
    ghost_frame::Show(owner, state.target, state.amount > 0.0f ? std::max(back, 0.01f) : 0.0f);
}

int DrawNavArrows(float dt, bool wanted, bool hasPrev, bool hasNext, float areaHeight) {
    static float reveal = 0.0f, hover[2] = {}, flash[2] = {}, time = 0.0f;
    static bool wasOver[2] = {};
    reveal = wanted ? std::min(reveal + dt / 0.3f, 1.0f) : std::max(reveal - dt / 0.16f, 0.0f);
    time += dt;
    if (reveal <= 0.0f) return 0;

    constexpr float kW = 15.0f, kH = 44.0f, kSide = 5.0f;
    InputActions& input = InputService::Actions();
    const float mx = input.CursorX(), my = input.CursorY();
    const float y = std::floor((areaHeight - kH) * 0.5f);
    UiDrawList& ui = UiService::Frame();

    int go = 0;
    for (int side = 0; side < 2; ++side) {
        if (!(side == 0 ? hasPrev : hasNext)) {
            wasOver[side] = false;
            hover[side] = 0.0f;
            continue;
        }
        const SafeArea safe = SafeArea::Get();
        float x = side == 0 ? safe.left + kSide : safe.right - kSide - kW;
        const bool over = wanted && reveal >= 1.0f && mx >= x - 4.0f && mx < x + kW + 4.0f &&
                          my >= y - 6.0f && my < y + kH + 6.0f;
        if (over && !wasOver[side]) Sfx::Play("menu_hover");
        wasOver[side] = over;
        hover[side] = over ? std::min(hover[side] + dt * 7.0f, 1.0f) : std::max(hover[side] - dt * 7.0f, 0.0f);
        flash[side] = std::max(flash[side] - dt * 3.0f, 0.0f);
        if (over) Pointer::BlockThisFrame();
        const bool key = wanted && input.Pressed(side == 0 ? "view_prev" : "view_next");
        if (key || (over && input.Pressed("pointer_click"))) go = side == 0 ? -1 : 1;
        if (go == (side == 0 ? -1 : 1)) flash[side] = 1.0f;

        const float a = reveal, e = hover[side];
        if (flash[side] > 0.6f) x += side == 0 ? -1.0f : 1.0f;
        ui.AddRect(UiRect{x, y, kW, kH}, UiColor{0.012f, 0.012f, 0.016f, 0.72f * a});
        const UiColor frame = Alpha(
            Mix(Mix(UiColor{0.3f, 0.3f, 0.33f, 1.0f}, UiColor{0.55f, 0.55f, 0.58f, 1.0f}, e), kAccent,
                flash[side]),
            a);
        ui.AddRect(UiRect{x, y, kW, 1.0f}, frame);
        ui.AddRect(UiRect{x, y + kH - 1.0f, kW, 1.0f}, frame);
        ui.AddRect(UiRect{x, y, 1.0f, kH}, frame);
        ui.AddRect(UiRect{x + kW - 1.0f, y, 1.0f, kH}, frame);
        const UiColor orange = Alpha(kAccent, a);
        for (const float cx : {x, x + kW - 1.0f}) {
            for (const float cy : {y, y + kH - 1.0f}) {
                ui.AddRect(UiRect{cx == x ? cx : cx - 2.0f, cy, 3.0f, 1.0f}, orange);
                ui.AddRect(UiRect{cx, cy == y ? cy : cy - 2.0f, 1.0f, 3.0f}, orange);
            }
        }
        // El triangulo, que cabecea hacia su lado con el raton encima.
        const float bob = std::round(std::sin(time * 6.0f) * e) * (side == 0 ? -1.0f : 1.0f);
        const UiColor glyph = Alpha(
            Mix(Mix(UiColor{0.62f, 0.62f, 0.65f, 1.0f}, UiColor{0.96f, 0.95f, 0.92f, 1.0f}, e), kAccent,
                flash[side]),
            a);
        for (int column = 0; column < 4; ++column) {
            const float tall = side == 0 ? 1.0f + column * 2.0f : 7.0f - column * 2.0f;
            ui.AddRect(UiRect{x + 5.0f + column + bob, y + std::floor((kH - tall) * 0.5f), 1.0f, tall}, glyph);
        }
    }
    if (go != 0) Sfx::Play("menu_click");
    return go;
}

void DrawMonitorNav(float dt) {
    static const char* const kViews[3] = {"MonitorIzq", "MonitorCentral", "MonitorDer"};
    int current = -1;
    for (int i = 0; i < 3; ++i) {
        if (Views::Current() == kViews[i]) current = i;
    }
    const bool wanted = current >= 0 && GameFlow::Current() == GameFlow::Stage::Playing &&
                        !GameFlow::Paused() && !Views::Cinematic() && !view_travel::Busy();
    const int go = DrawNavArrows(dt, wanted, true, true, UiService::Height());
    if (go != 0) view_travel::Go(kViews[(current + go + 3) % 3]);
}

void DrawBackBar(float dt) {
    static BarState state;
    const bool wanted = GameFlow::Current() == GameFlow::Stage::Playing && !GameFlow::Paused() &&
                        Views::Ready() && !Views::AtHome() && !Views::Cinematic() && !view_travel::Busy();
    state.reveal = wanted ? std::min(state.reveal + dt / 0.35f, 1.0f) : std::max(state.reveal - dt / 0.16f, 0.0f);
    state.flash = std::max(state.flash - dt * 3.0f, 0.0f);
    state.time += dt;
    if (state.reveal <= 0.0f) {
        state.holding = state.over = false;
        state.hover = 0.0f;
        return;
    }

    constexpr float kW = 124.0f, kH = 15.0f, kMargin = 7.0f;
    const bool atTop = SplitView::IsOpen();
    const float x = std::floor((UiService::Width() - kW) * 0.5f);
    // En las vistas divididas va arriba: abajo esta el panel.
    const SafeArea safe = SafeArea::Get();
    float y = atTop ? safe.top + kMargin : safe.bottom - kMargin - kH;

    InputActions& input = InputService::Actions();
    const float mx = input.CursorX(), my = input.CursorY();
    const bool over = wanted && state.reveal >= 1.0f && mx >= x - 4.0f && mx < x + kW + 4.0f &&
                      my >= y - 3.0f && my < y + kH + 3.0f;
    if (over && !state.over) Sfx::Play("menu_hover");
    state.over = over;
    state.hover = over ? std::min(state.hover + dt * 7.0f, 1.0f) : std::max(state.hover - dt * 7.0f, 0.0f);
    if (over) Pointer::BlockThisFrame();

    // Se activa al SOLTAR, como una tecla: se puede arrepentir arrastrando.
    const bool held = input.CurrentFrame().MouseButtonDown(MouseButton::Left);
    if (over && input.Pressed("pointer_click")) state.holding = true;
    if (state.holding && !held) {
        state.holding = false;
        if (over) {
            state.flash = 1.0f;
            Sfx::Play("menu_click");
            view_travel::Back();
        }
    }

    const float a = state.reveal;
    const float e = state.hover < 0.5f ? 2.0f * state.hover * state.hover
                                       : 1.0f - 2.0f * (1.0f - state.hover) * (1.0f - state.hover);
    const bool sunk = state.holding || state.flash > 0.6f;
    if (sunk) y += 1.0f;

    UiDrawList& ui = UiService::Frame();
    ui.AddRect(UiRect{x, y, kW, kH}, UiColor{0.012f, 0.012f, 0.016f, 0.72f * a});
    UiColor frame = Mix(UiColor{0.3f, 0.3f, 0.33f, 1.0f}, UiColor{0.55f, 0.55f, 0.58f, 1.0f}, e);
    frame = Alpha(Mix(frame, kAccent, state.flash), a);
    ui.AddRect(UiRect{x, y, kW, 1.0f}, frame);
    ui.AddRect(UiRect{x, y + kH - 1.0f, kW, 1.0f}, frame);
    ui.AddRect(UiRect{x, y, 1.0f, kH}, frame);
    ui.AddRect(UiRect{x + kW - 1.0f, y, 1.0f, kH}, frame);

    if (!sunk) ui.AddRect(UiRect{x + 1.0f, y + kH, kW - 2.0f, 1.0f}, UiColor{0, 0, 0, 0.6f * a});

    const UiColor orange = Alpha(kAccent, a);
    for (int right = 0; right < 2; ++right) {
        for (int bottom = 0; bottom < 2; ++bottom) {
            const float cx = right ? x + kW - 1.0f : x, cy = bottom ? y + kH - 1.0f : y;
            ui.AddRect(UiRect{right ? cx - 3.0f : cx, cy, 4.0f, 1.0f}, orange);
            ui.AddRect(UiRect{cx, bottom ? cy - 3.0f : cy, 1.0f, 4.0f}, orange);
        }
    }

    const std::string text = "BACK";
    const float tw = static_cast<float>(MeasureTextWidth(text, 1)) + 3.0f; // 1 px entre letras
    const float ty = y + 4.0f;
    const float tx = x + std::floor((kW - tw) * 0.5f);
    const UiColor color =
        Alpha(Mix(Mix(UiColor{0.62f, 0.62f, 0.65f, 1.0f}, UiColor{0.96f, 0.95f, 0.92f, 1.0f}, e), kAccent, state.flash), a);
    for (size_t i = 0; i < text.size(); ++i) {
        ui.AddText(tx + i * (kGlyphAdvance + 1), ty, text.substr(i, 1), color, 1);
    }

    // Los triangulos apuntan hacia donde se sale, y cabecean con el raton encima.
    const float bob = std::fmod(state.time, 1.2f) < 0.6f && e > 0.5f ? (atTop ? -1.0f : 1.0f) : 0.0f;
    const float gap = std::floor(8.5f - 3.0f * e);
    const UiColor chevron = Alpha(kAccent, a * (0.55f + 0.45f * e));
    for (const float left : {tx - gap - 5.0f, tx + tw + gap}) {
        for (int row = 0; row < 3; ++row) {
            const float width = atTop ? 1.0f + row * 2.0f : 5.0f - row * 2.0f;
            ui.AddRect(UiRect{left + std::floor((5.0f - width) * 0.5f), ty + 2.0f + row + bob, width, 1.0f}, chevron);
        }
    }

    const float lw = std::floor((tw + 2.0f * gap + 10.0f) * e / 2.0f) * 2.0f;
    if (lw > 0.0f) ui.AddRect(UiRect{x + std::floor((kW - lw) * 0.5f), y + kH - 3.0f, lw, 1.0f}, Alpha(kAccent, a * e));

    // La tecla del atajo, a la derecha.
    const std::string key = "SPACE";
    const float kw = static_cast<float>(MeasureTextWidth(key, 1));
    const float kx = x + kW + 6.0f;
    const UiColor dim{0.36f, 0.36f, 0.39f, a};
    ui.AddRect(UiRect{kx - 2.0f, ty - 2.0f, kw + 4.0f, 11.0f}, UiColor{0.012f, 0.012f, 0.016f, 0.72f * a});
    ui.AddRect(UiRect{kx - 2.0f, ty - 2.0f, kw + 4.0f, 1.0f}, dim);
    ui.AddRect(UiRect{kx - 2.0f, ty + 8.0f, kw + 4.0f, 1.0f}, dim);
    ui.AddText(kx, ty, key, dim, 1);
}

static bool s_mapGlow = false;

void SetMapButtonGlow(bool on) { s_mapGlow = on; }


bool DrawMapButton(float dt, bool wanted) {
    static BarState state;
    state.reveal = wanted ? std::min(state.reveal + dt / 0.35f, 1.0f) : std::max(state.reveal - dt / 0.16f, 0.0f);
    state.flash = std::max(state.flash - dt * 3.0f, 0.0f);
    state.time += dt;
    if (state.reveal <= 0.0f) {
        state.holding = state.over = false;
        state.hover = 0.0f;
        return false;
    }

    constexpr float kW = static_cast<float>(mapbutton::kWidth), kH = static_cast<float>(mapbutton::kHeight), kMargin = 7.0f;
    const SafeArea safe = SafeArea::Get();
    const float x = std::floor((UiService::Width() - kW) * 0.5f);
    float y = safe.top + kMargin;

    InputActions& input = InputService::Actions();
    const float mx = input.CursorX(), my = input.CursorY();
    const bool over = wanted && state.reveal >= 1.0f && mx >= x - 4.0f && mx < x + kW + 4.0f &&
                      my >= y - 3.0f && my < y + kH + 3.0f;
    if (over && !state.over) Sfx::Play("menu_hover");
    state.over = over;
    state.hover = over ? std::min(state.hover + dt * 7.0f, 1.0f) : std::max(state.hover - dt * 7.0f, 0.0f);
    if (over) Pointer::BlockThisFrame();

    bool clicked = false;
    const bool held = input.CurrentFrame().MouseButtonDown(MouseButton::Left);
    if (over && input.Pressed("pointer_click")) state.holding = true;
    if (state.holding && !held) {
        state.holding = false;
        if (over) {
            state.flash = 1.0f;
            Sfx::Play("menu_click");
            clicked = true;
        }
    }

    const float a = state.reveal;
    const float e = state.hover < 0.5f ? 2.0f * state.hover * state.hover
                                       : 1.0f - 2.0f * (1.0f - state.hover) * (1.0f - state.hover);
    const bool sunk = state.holding || state.flash > 0.6f;
    if (sunk) y += 1.0f;

    UiDrawList& ui = UiService::Frame();
    const float lift = 0.35f * e + 0.65f * state.flash;
    for (const mapbutton::Run& run : mapbutton::kRuns) {
        const mapbutton::Color& c = mapbutton::kPalette[run.color];
        const UiColor base{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f};
        const UiColor lit = c.a > 200 ? Mix(base, UiColor{1.0f, 1.0f, 1.0f, base.a}, lift) : base;
        ui.AddRect(UiRect{x + run.x, y + run.y, static_cast<float>(run.n), 1.0f}, Alpha(lit, a));
    }
    if (!sunk) ui.AddRect(UiRect{x + 1.0f, y + kH, kW - 2.0f, 1.0f}, UiColor{0, 0, 0, 0.6f * a});
    if (s_mapGlow) {
        const float pulse = 0.5f + 0.5f * std::sin(state.time * 3.6f);
        ui.AddRect(UiRect{x, y, kW, kH}, UiColor{1.0f, 0.74f, 0.20f, (0.08f + 0.22f * pulse) * a});
        ui.AddRectOutline(UiRect{x - 2.0f, y - 2.0f, kW + 4.0f, kH + 4.0f}, UiColor{1.0f, 0.80f, 0.30f, (0.45f + 0.55f * pulse) * a}, 1.0f);
    }


    const float ty = y + 4.0f;
    const std::string key = "SPACE";
    const float kw = static_cast<float>(MeasureTextWidth(key, 1));
    const float kx = x + kW + 6.0f;
    const UiColor dim{0.36f, 0.36f, 0.39f, a};
    ui.AddRect(UiRect{kx - 2.0f, ty - 2.0f, kw + 4.0f, 11.0f}, UiColor{0.012f, 0.012f, 0.016f, 0.72f * a});
    ui.AddRect(UiRect{kx - 2.0f, ty - 2.0f, kw + 4.0f, 1.0f}, dim);
    ui.AddRect(UiRect{kx - 2.0f, ty + 8.0f, kw + 4.0f, 1.0f}, dim);
    ui.AddText(kx, ty, key, dim, 1);
    return clicked;
}

} // namespace anomaly

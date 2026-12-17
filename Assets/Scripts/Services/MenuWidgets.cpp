#include "MenuWidgets.h"
#include "Accent.h"

#include "../Core/Endings.h"
#include "GameWorld.h"
#include "Settings.h"
#include "Sfx.h"

#include "Engine/Input/InputService.h"
#include "Engine/UI/PixelFont.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

using namespace strace;

namespace anomaly {

namespace {

// La misma paleta que el menu principal (menu_button.gd).
const UiColor kIdle{0.5f, 0.5f, 0.53f, 1.0f};
const UiColor kPrimaryIdle{0.72f, 0.72f, 0.74f, 1.0f};
const UiColor kHover{0.96f, 0.95f, 0.92f, 1.0f};
const UiColor& kAccent = anomaly::accent::Slot();
const UiColor kDim{0.36f, 0.36f, 0.39f, 1.0f};

struct Anim {
    float hover = 0.0f;
    float flash = 0.0f;
    bool over = false;
};

struct State {
    std::unordered_map<std::string, Anim> anims;
    float dt = 0.016f;
    float x = 0.0f;
    float y = 0.0f;
    bool click = false;
};

State& Get() {
    static State s;
    return s;
}

UiColor Mix(const UiColor& a, const UiColor& b, float t) {
    return UiColor{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1.0f};
}

float EaseHover(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t < 0.5f ? 0.5f * std::pow(2.0f * t, 2.0f) : 1.0f - 0.5f * std::pow(2.0f * (1.0f - t), 2.0f);
}

void Step(Anim& a, bool over) {
    const float dt = Get().dt;
    a.hover = over ? std::min(a.hover + dt * 7.0f, 1.0f) : std::max(a.hover - dt * 7.0f, 0.0f);
    a.flash = std::max(a.flash - dt * 3.0f, 0.0f);
}

struct Row {
    const char* id;
    const char* label;
    enum Kind { Toggle, Level, Graphics } kind;
};

const Row kRows[] = {
    {"fullscreen", "FULLSCREEN", Row::Toggle},        {"vsync", "VSYNC", Row::Toggle},
    {"master_volume", "MASTER VOLUME", Row::Level},   {"music_volume", "MUSIC VOLUME", Row::Level},
    {"sfx_volume", "SFX VOLUME", Row::Level},         {"mute_unfocused", "MUTE UNFOCUSED", Row::Toggle},
    {"reduce_flashing", "REDUCE FLASHING", Row::Toggle}, {"bloom", "BLOOM", Row::Toggle},
    {"extra_lights", "EXTRA LIGHTS", Row::Toggle},    {"graphics", "GRAPHICS", Row::Graphics},
    {"show_fps", "SHOW FPS", Row::Toggle},
};

const char* GraphicsName(int g) { return g <= 0 ? "FAST" : (g == 1 ? "MEDIUM" : "HIGH"); }

} // namespace

void MenuWidgets::BeginFrame(float dt) {
    State& s = Get();
    s.dt = dt;
    const InputActions& in = InputService::Actions();
    s.x = in.CursorX();
    s.y = in.CursorY();
    s.click = in.Pressed("pointer_click");
}

bool MenuWidgets::Clicked() { return Get().click; }
float MenuWidgets::CursorX() { return Get().x; }
float MenuWidgets::CursorY() { return Get().y; }

bool MenuWidgets::Button(UiDrawList& ui, const std::string& id, const std::string& text, int cx, int y,
                         float alpha, bool interactive, bool primary) {
    State& s = Get();
    Anim& a = s.anims[id];
    const int tw = MeasureTextWidth(text);
    const int bw = tw + 28;
    const int bx = cx - bw / 2;
    constexpr int kH = 12;
    const bool over = interactive && alpha >= 0.99f && s.x >= bx && s.x < bx + bw && s.y >= y - 2 &&
                      s.y < y + kH + 2;
    if (over && !a.over) Sfx::Play("menu_hover");
    a.over = over;
    Step(a, over);
    bool clicked = false;
    if (over && s.click) {
        clicked = true;
        a.flash = 1.0f;
        Sfx::Play("menu_click");
    }

    const float e = EaseHover(a.hover);
    UiColor col = Mix(primary ? kPrimaryIdle : kIdle, kHover, e);
    col = Mix(col, kAccent, a.flash);
    const int x0 = bx + 14;
    const int y0 = y + 1;
    ui.AddText(static_cast<float>(x0), static_cast<float>(y0), text, col.WithAlpha(alpha));
    if (e > 0.01f) {
        const int gap = static_cast<int>(std::lround(5.0f - 3.0f * e));
        const UiColor marker = kAccent.WithAlpha(e * alpha);
        ui.AddText(static_cast<float>(x0 - gap - kGlyphWidth), static_cast<float>(y0), ">", marker);
        ui.AddText(static_cast<float>(x0 + tw + gap), static_cast<float>(y0), "<", marker);
        const int lw = static_cast<int>(std::lround(tw * e / 2.0f)) * 2;
        if (lw > 0) {
            ui.AddRect(UiRect{static_cast<float>(x0 + (tw - lw) / 2), static_cast<float>(y0 + 9),
                              static_cast<float>(lw), 1.0f},
                       marker);
        }
    }
    return clicked;
}

void MenuWidgets::Title(UiDrawList& ui, const std::string& text, int cx, int y, float alpha) {
    constexpr int kScale = 2;
    const int tw = MeasureTextWidth(text, kScale);
    ui.AddText(static_cast<float>(cx - tw / 2), static_cast<float>(y), text, kHover.WithAlpha(alpha), kScale);
    ui.AddRect(UiRect{static_cast<float>(cx - tw / 2), static_cast<float>(y + 7 * kScale + 4),
                      static_cast<float>(tw), 1.0f},
               kAccent.WithAlpha(0.55f * alpha));
}

bool MenuWidgets::SettingsPage(UiDrawList& ui, int width, int height, float alpha, bool interactive) {
    State& s = Get();
    const int cx = width / 2;
    Title(ui, "SETTINGS", cx, 20, alpha);

    constexpr int kTop = 45;
    constexpr int kStep = 9;
    constexpr int kLabelX = 52;
    const int valueRight = width - 52;

    for (int i = 0; i < static_cast<int>(sizeof(kRows) / sizeof(kRows[0])); ++i) {
        const Row& row = kRows[i];
        const int y = kTop + i * kStep;
        Anim& a = s.anims[std::string("row:") + row.id];
        const bool over = interactive && alpha >= 0.99f && s.x >= kLabelX - 6 && s.x < valueRight + 6 &&
                          s.y >= y - 1 && s.y < y + kStep - 1;
        if (over && !a.over) Sfx::Play("menu_hover", -6.0f);
        a.over = over;
        Step(a, over);
        const float e = EaseHover(a.hover);
        const UiColor labelCol = Mix(kIdle, kHover, e).WithAlpha(alpha);
        ui.AddText(static_cast<float>(kLabelX), static_cast<float>(y), row.label, labelCol);
        if (e > 0.01f) {
            ui.AddRect(UiRect{static_cast<float>(kLabelX - 6), static_cast<float>(y), 1.0f, 7.0f},
                       kAccent.WithAlpha(e * alpha));
        }

        const int value = Settings::Get(row.id);
        std::string text;
        if (row.kind == Row::Toggle) text = value ? "ON" : "OFF";
        else if (row.kind == Row::Graphics) text = GraphicsName(value);
        else text = "< " + std::to_string(value) + " >";
        const UiColor valueCol =
            (row.kind == Row::Toggle && !value ? kDim : Mix(kPrimaryIdle, kAccent, e)).WithAlpha(alpha);
        const int vw = MeasureTextWidth(text);
        const int vx = valueRight - vw;
        ui.AddText(static_cast<float>(vx), static_cast<float>(y), text, valueCol);

        if (over && s.click) {
            Sfx::Play("menu_click", -4.0f);
            a.flash = 1.0f;
            if (row.kind == Row::Toggle) {
                Settings::Toggle(row.id);
            } else if (row.kind == Row::Graphics) {
                Settings::Set(row.id, (value + 1) % 3);
            } else {
                // Mitad izquierda del valor baja, la derecha sube; fuera del
                // valor (sobre la etiqueta), sube y da la vuelta.
                const bool left = s.x < vx + vw / 2.0f && s.x >= vx - 4;
                int next = value + (left ? -1 : 1);
                if (s.x < vx - 4 && next > Settings::kLevelMax) next = 0;
                Settings::Set(row.id, std::clamp(next, 0, Settings::kLevelMax));
            }
        }
    }

    return Button(ui, "settings_back", "BACK", cx, 149, alpha, interactive);
}

bool MenuWidgets::EndingsPage(UiDrawList& ui, int width, int height, float alpha, bool interactive) {
    const int cx = width / 2;
    const Endings& ledger = GameWorld::EndingsLedger();
    Title(ui, "ENDINGS  " + std::to_string(ledger.Count()) + "/" + std::to_string(Endings::kCount), cx, 20, alpha);

    constexpr int kTop = 45;
    constexpr int kStep = 16;
    const auto& all = Endings::All();
    for (int i = 0; i < Endings::kCount; ++i) {
        const EndingInfo& e = all[static_cast<size_t>(i)];
        const bool unlocked = ledger.IsUnlocked(e.id);
        const int y = kTop + i * kStep;
        const int x = 56;
        ui.AddRect(UiRect{static_cast<float>(x - 10), static_cast<float>(y + 1), 4.0f, 4.0f},
                   (unlocked ? kAccent : kDim).WithAlpha(alpha));
        ui.AddText(static_cast<float>(x), static_cast<float>(y), unlocked ? e.title : "? ? ?",
                   (unlocked ? kHover : kIdle).WithAlpha(alpha));
        ui.AddText(static_cast<float>(x), static_cast<float>(y + 8), unlocked ? "UNLOCKED" : e.hint,
                   (unlocked ? kAccent : kDim).WithAlpha(alpha * (unlocked ? 0.7f : 1.0f)));
    }
    return Button(ui, "endings_back", "BACK", cx, 149, alpha, interactive);
}

} // namespace anomaly

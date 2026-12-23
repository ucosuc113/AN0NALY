// Las franjas de cine de las secuencias. Port de
// `Proyectos godot/AN0MALY/scripts/cinematic_bars.gd`.
//
// Entran desde arriba y abajo; en la de abajo se escribe un subtitulo tipo
// terminal, letra por letra, con un cursor que late y una marca naranja; en la
// de arriba, un "REC" que parpadea y el reloj de la toma.
//
//     co_await CinematicBars::Show("PHASE 01 // PLASMA INJECTION");
//     CinematicBars::SetCaption("EMITTERS ONLINE", CinematicBars::OkColor());
//     co_await CinematicBars::Hide();
//
// Es una fachada con estado por proceso, como `Views`, y por la misma razon:
// hay UNAS franjas, no unas por script, y la secuencia que las usa no tiene
// forma de recibir un puntero a ellas.
//
// EL CURSOR NO ES UN GLIFO. En Godot es el caracter "0x2588" de `pixel_font.gd`,
// y el `PixelFont` del motor solo trae los 95 del ASCII. Se dibuja como un
// rectangulo del tamano de un glifo, que es exactamente lo que ese caracter es.

#include "../Services/Sfx.h"
#include "../Services/CinematicBars.h"
#include "../Services/OneTween.h"
#include "../Services/SafeArea.h"

#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Gameplay/Tween.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiService.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace strace;

namespace anomaly {

namespace {

constexpr int kBarHeight = 16;
constexpr int kGlyphHeight = 7;
constexpr float kTypeInterval = 0.035f;

const UiColor kText = UiColor::Rgb(0.96f, 0.95f, 0.92f);
const UiColor kDim = UiColor::Rgb(0.42f, 0.42f, 0.45f);
const UiColor kAccent = UiColor::Rgb(1.0f, 0.52f, 0.14f);
const UiColor kOk = UiColor::Rgb(0.45f, 1.0f, 0.55f);

struct BarsState {
    bool visible = false;
    // 0 = cerradas, 1 = abiertas del todo. Lo mueve un tween del motor.
    float open = 0.0f;
    float time = 0.0f;

    std::string caption;
    int shownChars = 0;
    UiColor captionColor = kText;

    // Cada `SetCaption` invalida al anterior: sin esto, dos subtitulos
    // encadenados se escriben entrelazados letra a letra.
    int typingId = 0;
    int phase = 0;
    float progress = 0.0f;
};

BarsState& State() {
    static BarsState state;
    return state;
}

// `ease(x, 0.5)` de Godot, el mismo que ya usa ReactorSim: un ease-out
// cuadratico.
float EaseOutQuad(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    const float inv = 1.0f - x;
    return 1.0f - inv * inv;
}

void DrawBeamLine(UiDrawList& ui, const BarsState& state, const SafeArea& safe, float upper, float lower, float bh) {
    const char* const numerals[4] = {"I", "II", "III", "IV"};
    const UiColor steel = UiColor::Rgb(0.46f, 0.54f, 0.62f);
    const UiColor ember = UiColor::Rgb(1.0f, 0.62f, 0.26f);
    const char* numeral = numerals[std::clamp(state.phase, 1, 4) - 1];
    const float middle = std::floor((safe.left + safe.right) * 0.5f);
    const float top = upper - bh + std::floor((bh - kGlyphHeight) * 0.5f);
    ui.AddText(std::floor(middle - static_cast<float>(MeasureTextWidth(numeral, 1)) * 0.5f), top, numeral, steel, 1);

    const float travelled = (static_cast<float>(state.phase - 1) + state.progress) * 0.25f;
    const float gap = std::floor((middle - safe.left) * (1.0f - travelled));
    ui.AddRect(UiRect{safe.left, lower, middle - gap - safe.left, 1.0f}, steel.WithAlpha(0.35f));
    ui.AddRect(UiRect{middle + gap, lower, safe.right - middle - gap, 1.0f}, steel.WithAlpha(0.35f));
    for (int i = 0; i < 10; ++i) {
        const float fade = 1.0f - static_cast<float>(i) / 10.0f;
        const UiColor heat = ember.WithAlpha(fade * fade);
        ui.AddRect(UiRect{middle - gap - static_cast<float>(i), lower, 1.0f, 1.0f}, heat);
        ui.AddRect(UiRect{middle + gap + static_cast<float>(i), lower, 1.0f, 1.0f}, heat);
    }

    const int length = static_cast<int>(state.caption.size());
    if (length == 0) return;
    const float y = lower + std::floor((bh - kGlyphHeight) * 0.5f);
    const float x = std::floor(middle - static_cast<float>(MeasureTextWidth(state.caption, 1)) * 0.5f);
    const float centre = static_cast<float>(length - 1) * 0.5f;
    for (int i = 0; i < length; ++i) {
        const float inside = static_cast<float>(state.shownChars) - 2.0f * std::fabs(static_cast<float>(i) - centre);
        if (inside <= 0.0f) continue;
        const std::string before = state.caption.substr(0, static_cast<size_t>(i));
        const float advance = i == 0 ? 0.0f : static_cast<float>(MeasureTextWidth(before + "I", 1) - MeasureTextWidth("I", 1));
        const float solid = state.shownChars >= length ? 1.0f : std::clamp(inside / 6.0f, 0.25f, 1.0f);
        ui.AddText(x + advance, y, state.caption.substr(static_cast<size_t>(i), 1), state.captionColor.WithAlpha(solid), 1);
    }
}

} // namespace

UiColor CinematicBars::OkColor() { return kOk; }
UiColor CinematicBars::TextColor() { return kText; }
bool CinematicBars::Visible() { return State().visible; }

void CinematicBars::Follow(int phase, float progress) {
    State().phase = phase;
    State().progress = std::clamp(progress, 0.0f, 1.0f);
}

Co CinematicBars::Show(std::string caption) {
    BarsState& state = State();
    state.visible = true;
    state.phase = 0;
    state.progress = 0.0f;
    state.time = 0.0f;
    state.caption.clear();
    state.shownChars = 0;
    // OneTween y no `co_await TweenTo`: salteando una cinematica, el Hide llega
    // en el mismo frame, y la apertura (mas larga) ganaba al cierre y dejaba las
    // franjas puestas para siempre.
    OneTween(&state.open, 1.0f, 0.6f, Transition::Quart, Easing::Out, nullptr);
    co_await WaitSeconds(0.6f);
    if (!caption.empty()) co_await Type(std::move(caption), kText);
}

Co CinematicBars::Hide() {
    BarsState& state = State();
    OneTween(&state.open, 0.0f, 0.5f, Transition::Quart, Easing::In, nullptr);
    co_await WaitSeconds(0.5f);
    // Si mientras cerraba alguien volvio a abrir, siguen siendo visibles.
    if (state.open <= 0.0f) state.visible = false;
}

Co CinematicBars::Type(std::string text, UiColor color) {
    BarsState& state = State();
    const int id = ++state.typingId;
    state.caption = std::move(text);
    state.captionColor = color;
    state.shownChars = 0;
    const int length = static_cast<int>(state.caption.size());
    for (int i = 0; i < length; ++i) {
        // Si entro otro subtitulo mientras este se escribia, este se calla.
        if (id != state.typingId) co_return;
        state.shownChars = i + 1;
        if (state.phase == 0 && state.caption[static_cast<size_t>(i)] != ' ') Sfx::Play("crt_type", -12.0f, Sfx::Rand(0.95f, 1.1f));
        co_await WaitSeconds(kTypeInterval);
    }
}

void CinematicBars::SetCaption(const std::string& text, const UiColor& color) {
    StartCoroutine(Type(text, color));
}

void CinematicBars::Reset() {
    BarsState& state = State();
    state = BarsState{};
}

void CinematicBars::Draw(float deltaTime) {
    BarsState& state = State();
    if (state.open <= 0.0f) return;
    state.time += deltaTime;

    UiDrawList& ui = UiService::Frame();
    const float w = UiService::Width();
    const float h = UiService::Height();
    if (w <= 0.0f || h <= 0.0f) return;

    const float bh = std::floor(kBarHeight * EaseOutQuad(state.open) + 0.5f);
    const UiColor black = UiColor::Rgb(0.0f, 0.0f, 0.0f);
    // Cada franja mide `bh` DE LO QUE SE VE; el negro sigue hasta el borde de la
    // imagen para tapar tambien lo que se recorta.
    const SafeArea safe = SafeArea::Get();
    const float upper = safe.top + bh;    // borde interior de la de arriba
    const float lower = safe.bottom - bh; // y de la de abajo
    ui.AddRect(UiRect{0.0f, 0.0f, w, upper}, black);
    ui.AddRect(UiRect{0.0f, lower, w, h - lower}, black);
    if (state.open < 0.99f) return;
    if (state.phase > 0) {
        DrawBeamLine(ui, state, safe, upper, lower, bh);
        return;
    }

    // Lineas finas en el borde interior de las franjas.
    const UiColor edge = kDim.WithAlpha(0.5f);
    ui.AddRect(UiRect{0.0f, upper - 1.0f, w, 1.0f}, edge);
    ui.AddRect(UiRect{0.0f, lower, w, 1.0f}, edge);

    // Arriba: REC que parpadea y el reloj de la toma.
    const float ty = safe.top + std::floor((bh - kGlyphHeight) * 0.5f);
    if (std::fmod(state.time, 1.0f) < 0.6f) {
        ui.AddRect(UiRect{safe.left + 8.0f, ty + 2.0f, 3.0f, 3.0f}, kAccent);
    }
    ui.AddText(safe.left + 14.0f, ty, "REC", kDim, 1);

    const int seconds = static_cast<int>(state.time);
    char clock[32];
    // El tercer campo son 24 cuadros por segundo: es un reloj de camara, no de
    // reloj de pared, y por eso no son centesimas.
    std::snprintf(clock, sizeof(clock), "%02d:%02d:%02d", seconds / 60, seconds % 60,
                  static_cast<int>(std::fmod(state.time, 1.0f) * 24.0f));
    ui.AddText(safe.right - 8.0f - static_cast<float>(MeasureTextWidth(clock, 1)), ty, clock, kDim, 1);

    // Abajo: marca, subtitulo y cursor.
    if (state.caption.empty()) return;
    const float cy = lower + std::floor((bh - kGlyphHeight) * 0.5f);
    const std::string shown = state.caption.substr(0, static_cast<size_t>(state.shownChars));

    // Centrado por el ancho del subtitulo COMPLETO, no el escrito: si no, el
    // texto se desliza hacia la izquierda mientras se teclea.
    const float x = std::floor((w - static_cast<float>(MeasureTextWidth(state.caption, 1))) * 0.5f);
    ui.AddRect(UiRect{x - 7.0f, cy + 2.0f, 3.0f, 3.0f}, kAccent);
    ui.AddText(x, cy, shown, state.captionColor, 1);

    if (std::fmod(state.time, 0.8f) < 0.5f) {
        const float cx = x + static_cast<float>(MeasureTextWidth(shown, 1)) + (shown.empty() ? 0.0f : 1.0f);
        ui.AddRect(UiRect{cx, cy, 5.0f, static_cast<float>(kGlyphHeight)},
                   state.captionColor.WithAlpha(0.8f));
    }
}

} // namespace anomaly

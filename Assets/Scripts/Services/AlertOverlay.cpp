#include "AlertOverlay.h"
#include "SafeArea.h"

#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiService.h"

#include <algorithm>
#include <cmath>

using namespace strace;

namespace anomaly {

namespace {

const UiColor kAlertColor{1.0f, 0.2f, 0.15f, 1.0f};
const UiColor kBoxFill{0.01f, 0.01f, 0.015f, 0.85f};
const UiColor kDetailColor{0.96f, 0.95f, 0.92f, 1.0f};
const UiColor kHintColor{0.62f, 0.62f, 0.66f, 1.0f};

// La esquina de la franja compacta.
constexpr float kStripX = 9.0f;
constexpr float kStripY = 9.0f;

struct State {
    std::string text;
    std::string detail;
    std::string hint;
    std::string clock;
    UiColor color{1.0f, 1.0f, 1.0f, 1.0f};
    bool alert = false;
    float progress = -1.0f;
    float time = 0.0f;
    float period = 0.667f;
    bool compact = false;
    bool visible = true;

    // El cuadro grande temporal y lo que le queda.
    std::string bannerText;
    float bannerT = 0.0f;

    // EL BORDE ROJO SE FUNDE A MANO, sin tween. Un `TweenTo` necesita un dueno
    // (el `gameObject` que lo mantiene vivo) y una corrutina, y esto es un
    // servicio estatico sin nodo propio: pedirle uno prestado al HUD para animar
    // un solo float seria atarlo a quien lo dibuja. Un objetivo y una velocidad
    // dan el mismo fundido lineal en cuatro lineas.
    float vignette = 0.0f;
    float vignetteTarget = 0.0f;
    float vignetteRate = 1.0f;
};

State& Get() {
    static State state;
    return state;
}

void FadeVignette(State& s, float target, float seconds) {
    s.vignetteTarget = target;
    s.vignetteRate = seconds > 0.0f ? std::abs(target - s.vignette) / seconds : 1000.0f;
    if (s.vignetteRate <= 0.0f) s.vignetteRate = 1000.0f;
}

UiColor Darkened(const UiColor& c, float amount) {
    const float k = 1.0f - amount;
    return UiColor{c.r * k, c.g * k, c.b * k, c.a};
}

UiColor WithAlpha(const UiColor& c, float a) { return UiColor{c.r, c.g, c.b, std::max(a, 0.0f)}; }

// El triangulo de aviso, a la izquierda o a la derecha del cartel. Siete pixeles
// de alto, que es lo que mide una linea de `PixelFont`, para que se asiente con
// el texto en vez de flotar.
constexpr float kSignWidth = 7.0f;

void DrawWarningSign(UiDrawList& ui, float x, float y, const UiColor& color) {
    // Las cuatro corridas del triangulo, de la punta hacia abajo. La base va un
    // pixel mas ancha que la fila de encima porque si no la silueta se lee como
    // una flecha.
    ui.AddRect(UiRect{x + 3.0f, y, 1.0f, 1.0f}, color);
    ui.AddRect(UiRect{x + 2.0f, y + 1.0f, 3.0f, 1.0f}, color);
    ui.AddRect(UiRect{x + 1.0f, y + 2.0f, 2.0f, 1.0f}, color);
    ui.AddRect(UiRect{x + 4.0f, y + 2.0f, 2.0f, 1.0f}, color);
    ui.AddRect(UiRect{x, y + 3.0f, 2.0f, 1.0f}, color);
    ui.AddRect(UiRect{x + 5.0f, y + 3.0f, 2.0f, 1.0f}, color);
    ui.AddRect(UiRect{x, y + 4.0f, 7.0f, 1.0f}, color);
    // La admiracion de dentro: dos pixeles y un hueco.
    ui.AddRect(UiRect{x + 3.0f, y + 2.0f, 1.0f, 1.0f}, kBoxFill);
}

// El borde rojo que late con el pulso, en cinco escalones de pixeles como el
// resto de la UI.
void DrawVignette(UiDrawList& ui, const State& s) {
    if (s.vignette <= 0.0f) return;
    const SafeArea safe = SafeArea::Get();
    const float w = safe.right - safe.left;
    const float h = safe.bottom - safe.top;
    const float beat = 1.0f - std::fmod(s.time, s.period) / s.period;
    const float k = s.vignette * (0.35f + 0.65f * beat * beat);
    for (int i = 0; i < 5; ++i) {
        const float a = k * (0.32f - static_cast<float>(i) * 0.06f);
        if (a <= 0.0f) continue;
        const UiColor c = WithAlpha(kAlertColor, a);
        const float d = static_cast<float>(i) * 3.0f;
        if (w - d * 2.0f <= 0.0f || h - d * 2.0f - 6.0f <= 0.0f) break;
        const float x = safe.left, y = safe.top;
        ui.AddRect(UiRect{x + d, y + d, w - d * 2.0f, 3.0f}, c);
        ui.AddRect(UiRect{x + d, y + h - d - 3.0f, w - d * 2.0f, 3.0f}, c);
        ui.AddRect(UiRect{x + d, y + d + 3.0f, 3.0f, h - d * 2.0f - 6.0f}, c);
        ui.AddRect(UiRect{x + w - d - 3.0f, y + d + 3.0f, 3.0f, h - d * 2.0f - 6.0f}, c);
    }
}

// La franja de esquina: punto que late, reloj y pista. Nada en el medio de la
// pantalla, que es el punto entero de este modo.
void DrawStrip(UiDrawList& ui, const State& s) {
    const bool on = !s.alert || std::fmod(s.time, s.period) < s.period * 0.55f;
    const UiColor fc = on ? s.color : Darkened(s.color, 0.55f);
    const SafeArea safe = SafeArea::Get();
    const float sx = safe.left + kStripX, sy = safe.top + kStripY;
    ui.AddRect(UiRect{sx, sy + 1.0f, 3.0f, 3.0f}, fc);

    float x = sx + 6.0f;
    if (!s.clock.empty()) {
        ui.AddText(x, sy, s.clock, s.color);
        x += static_cast<float>(MeasureTextWidth(s.clock, 1)) + 7.0f;
    }
    if (!s.hint.empty()) {
        ui.AddText(x, sy, s.hint, kHintColor);
    }
    if (s.progress >= 0.0f) {
        constexpr float pw = 46.0f;
        ui.AddRect(UiRect{sx, sy + 10.0f, pw, 1.0f}, WithAlpha(s.color, 0.25f));
        const float filled = std::floor(pw * std::clamp(s.progress, 0.0f, 1.0f));
        if (filled > 0.0f) {
            ui.AddRect(UiRect{sx, sy + 10.0f, filled, 1.0f}, s.color);
        }
    }
}

// El cuadro central. Con `flashing`, el mensaje del banner va SOLO: sin cuenta,
// sin pista y sin barra, para que se lea de un golpe.
void DrawBox(UiDrawList& ui, const State& s, bool flashing) {
    const float w = UiService::Width();
    const std::string& body = flashing ? s.bannerText : s.text;
    const std::string detail = flashing ? std::string() : s.detail;
    const std::string hint = flashing ? std::string() : s.hint;
    const float progress = flashing ? -1.0f : s.progress;
    const bool signed_ = s.alert || flashing;

    const float textW = static_cast<float>(MeasureTextWidth(body, 1));
    // El cartel con sus dos triangulos mide el texto mas los signos y sus
    // separaciones.
    const float labelW = signed_ ? textW + (kSignWidth + 3.0f) * 2.0f : textW;
    const float widest = std::max(labelW, std::max(static_cast<float>(MeasureTextWidth(detail, 1)),
                                                   static_cast<float>(MeasureTextWidth(hint, 1))));
    const float bw = widest + 14.0f;
    const float bh = 13.0f + (detail.empty() ? 0.0f : 9.0f) + (hint.empty() ? 0.0f : 9.0f) +
                     (progress >= 0.0f ? 5.0f : 0.0f);
    const float bx = std::floor((w - bw) * 0.5f);
    constexpr float by = 22.0f;

    ui.AddRect(UiRect{bx, by, bw, bh}, kBoxFill);

    const UiColor base = flashing ? kAlertColor : s.color;
    const bool on = !signed_ || std::fmod(s.time, 0.8f) < 0.55f;
    const UiColor fc = on ? base : Darkened(base, 0.5f);
    ui.AddRect(UiRect{bx, by, bw, 1.0f}, fc);
    ui.AddRect(UiRect{bx, by + bh - 1.0f, bw, 1.0f}, fc);
    ui.AddRect(UiRect{bx, by, 1.0f, bh}, fc);
    ui.AddRect(UiRect{bx + bw - 1.0f, by, 1.0f, bh}, fc);

    const float labelX = std::floor((w - labelW) * 0.5f);
    if (signed_) {
        DrawWarningSign(ui, labelX, by + 4.0f, fc);
        ui.AddText(labelX + kSignWidth + 3.0f, by + 3.0f, body, fc);
        DrawWarningSign(ui, labelX + labelW - kSignWidth, by + 4.0f, fc);
    } else {
        ui.AddText(labelX, by + 3.0f, body, fc);
    }

    float y = by + 12.0f;
    if (!detail.empty()) {
        ui.AddText(std::floor((w - static_cast<float>(MeasureTextWidth(detail, 1))) * 0.5f), y,
                   detail, kDetailColor);
        y += 9.0f;
    }
    if (!hint.empty()) {
        ui.AddText(std::floor((w - static_cast<float>(MeasureTextWidth(hint, 1))) * 0.5f), y, hint,
                   kHintColor);
        y += 9.0f;
    }
    if (progress >= 0.0f) {
        const float pw = bw - 14.0f;
        ui.AddRect(UiRect{bx + 7.0f, y, pw, 3.0f}, WithAlpha(s.color, 0.25f));
        const float filled = std::floor(pw * std::clamp(progress, 0.0f, 1.0f));
        if (filled > 0.0f) ui.AddRect(UiRect{bx + 7.0f, y, filled, 3.0f}, s.color);
    }
}

} // namespace

void AlertOverlay::Reset() {
    Get() = State{};
}

void AlertOverlay::ShowAlert(std::string_view text, float period) {
    State& s = Get();
    s.period = period;
    // Si el cartel no cambio, NO se reinicia el fundido. Es la razon por la que
    // esta comprobacion existe: quien avisa lo llama todos los frames.
    if (s.text == text && s.alert) return;
    s.text = text;
    s.alert = true;
    s.color = kAlertColor;
    FadeVignette(s, 1.0f, 0.6f);
}

void AlertOverlay::ShowNotice(std::string_view text, const UiColor& color) {
    State& s = Get();
    if (s.text == text && !s.alert && s.color.r == color.r && s.color.g == color.g &&
        s.color.b == color.b) {
        return;
    }
    s.text = text;
    s.color = color;
    s.alert = false;
    FadeVignette(s, 0.0f, 1.0f);
}

void AlertOverlay::SetDetail(std::string_view text) { Get().detail = text; }
void AlertOverlay::SetHint(std::string_view text) { Get().hint = text; }
void AlertOverlay::SetClock(std::string_view text) { Get().clock = text; }
void AlertOverlay::SetProgress(float value) { Get().progress = value; }

void AlertOverlay::Clear() {
    State& s = Get();
    s.text.clear();
    s.detail.clear();
    s.hint.clear();
    s.clock.clear();
    s.progress = -1.0f;
    s.alert = false;
    s.bannerText.clear();
    s.bannerT = 0.0f;
    FadeVignette(s, 0.0f, 0.8f);
}

void AlertOverlay::SetCompact(bool value) { Get().compact = value; }
bool AlertOverlay::Compact() { return Get().compact; }

void AlertOverlay::FlashBanner(std::string_view text, float seconds) {
    State& s = Get();
    s.bannerText = text;
    // El MAXIMO y no una asignacion: dos avisos encimados no tienen que
    // acortarse el uno al otro.
    s.bannerT = std::max(s.bannerT, seconds);
    FadeVignette(s, 1.0f, 0.4f);
}

bool AlertOverlay::BannerActive() {
    const State& s = Get();
    return s.bannerT > 0.0f && !s.bannerText.empty();
}

void AlertOverlay::SetVisible(bool value) { Get().visible = value; }
bool AlertOverlay::Visible() { return Get().visible; }

const std::string& AlertOverlay::Title() { return Get().text; }
const std::string& AlertOverlay::Detail() { return Get().detail; }
const std::string& AlertOverlay::Hint() { return Get().hint; }
bool AlertOverlay::IsAlert() { return Get().alert; }
float AlertOverlay::Progress() { return Get().progress; }
float AlertOverlay::Vignette() { return Get().vignette; }

void AlertOverlay::Draw(UiDrawList& ui, float deltaSeconds) {
    State& s = Get();
    s.time += deltaSeconds;
    if (s.bannerT > 0.0f) s.bannerT = std::max(s.bannerT - deltaSeconds, 0.0f);

    // El fundido del borde avanza SIEMPRE, incluso invisible: al volver de una
    // vista de monitor, el borde tiene que estar donde le corresponde y no
    // arrancar el fundido de cero.
    if (s.vignette != s.vignetteTarget) {
        const float step = s.vignetteRate * deltaSeconds;
        s.vignette = s.vignette < s.vignetteTarget ? std::min(s.vignette + step, s.vignetteTarget)
                                                   : std::max(s.vignette - step, s.vignetteTarget);
    }

    if (!s.visible) return;

    DrawVignette(ui, s);

    const bool flashing = BannerActive();
    if (s.text.empty() && !flashing) return;
    if (s.compact && !flashing) {
        DrawStrip(ui, s);
    } else {
        DrawBox(ui, s, flashing);
    }
}

} // namespace anomaly

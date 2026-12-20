#include "../Data/SettingsTabs.h"
#include "../Services/GameFlow.h"
#include "../Services/Pointer.h"
#include "../Services/Settings.h"
#include "../Services/Sfx.h"
#include "../Services/Views.h"
#include "facility2/Fase1.h"
#include "../Services/Accent.h"

#include "Engine/Audio/AudioMixer.h"
#include "Engine/Audio/AudioService.h"
#include "Engine/Diagnostics/Log.h"
#include "Engine/Input/InputService.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiService.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;
using anomaly::settings_ui::kTabs;
using anomaly::settings_ui::kTabCount;
using anomaly::settings_ui::Row;

namespace {

const UiColor kFrame{0.3f, 0.3f, 0.33f, 1.0f};
const UiColor kTitle{0.96f, 0.95f, 0.92f, 1.0f};
const UiColor kDim{0.42f, 0.42f, 0.45f, 1.0f};
const UiColor& kAccent = anomaly::accent::Slot();
const UiColor kIdle{0.5f, 0.5f, 0.53f, 1.0f};
const UiColor kPrimaryIdle{0.72f, 0.72f, 0.74f, 1.0f};

constexpr int kRowY = 49;
constexpr int kRowStep = 12;
constexpr int kSegW = 4;

float Saturate(float t) { return std::clamp(t, 0.0f, 1.0f); }
// El tramo [delay, delay+dur] del reloj `t`, en 0..1.
float Span(float t, float delay, float dur) { return Saturate((t - delay) / dur); }
float Sine(float x) { return 0.5f - 0.5f * std::cos(x * 3.14159265f); }
float QuartOut(float x) { return 1.0f - std::pow(1.0f - x, 4.0f); }
float QuartIn(float x) { return x * x * x * x; }
float QuartInOut(float x) { return x < 0.5f ? 8.0f * x * x * x * x : 1.0f - std::pow(2.0f - 2.0f * x, 4.0f) / 2.0f; }
float Smooth(float a, float b, float v) {
    const float x = Saturate((v - a) / (b - a));
    return x * x * (3.0f - 2.0f * x);
}

UiColor Mix(const UiColor& a, const UiColor& b, float t) {
    return UiColor{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}
UiColor Darker(const UiColor& c, float k) { return UiColor{c.r * (1.0f - k), c.g * (1.0f - k), c.b * (1.0f - k), c.a}; }

// --- El disolvente (dither_reveal.gdshader) --------------------------------
// Los pixeles se encienden en orden Bayer 4x4 mezclado con ruido, y los que
// estan a punto de aparecer brillan en naranja, como chispas. Aqui no hay
// shader por elemento: se decide pixel a pixel, solo mientras dura.

void Px(UiDrawList& ui, int x, int y, const UiColor& color, float reveal) {
    static const int kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    const float bayer = (kBayer[(x & 3) + (y & 3) * 4] + 0.5f) / 16.0f;
    const float raw = std::sin(x * 12.9898f + y * 78.233f) * 43758.5453f;
    const float threshold = bayer + ((raw - std::floor(raw)) - bayer) * 0.35f;
    const float p = reveal * 1.12f;
    if (threshold > p) return;
    const UiColor c = threshold > p - 0.12f ? UiColor{kAccent.r, kAccent.g, kAccent.b, color.a} : color;
    ui.AddRect(UiRect{(float)x, (float)y, 1.0f, 1.0f}, c);
}

void Box(UiDrawList& ui, int x, int y, int w, int h, const UiColor& color, float reveal) {
    if (reveal <= 0.0f) return;
    if (reveal >= 1.0f) {
        ui.AddRect(UiRect{(float)x, (float)y, (float)w, (float)h}, color);
        return;
    }
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) Px(ui, x + i, y + j, color, reveal);
}

int Width(const std::string& text, int scale = 1, int tracking = 0) {
    return MeasureTextWidth(text, scale) + tracking * std::max((int)text.size() - 1, 0);
}

void Text(UiDrawList& ui, const std::string& text, int x, int y, const UiColor& color, float reveal,
          int scale = 1, int tracking = 0) {
    if (reveal <= 0.0f) return;
    for (char c : text) {
        const Glyph& glyph = GlyphFor(c);
        for (int row = 0; row < kGlyphHeight; ++row)
            for (int col = 0; col < kGlyphWidth; ++col)
                if (glyph.Lit(col, row)) Box(ui, x + col * scale, y + row * scale, scale, scale, color, reveal);
        x += kGlyphAdvance * scale + tracking;
    }
}

// Los triangulos de los lados ("▶" y "◀" del original; la fuente es ASCII).
void Arrow(UiDrawList& ui, int x, int y, int dir, const UiColor& color, float reveal) {
    for (int i = 0; i < 3; ++i) Box(ui, dir > 0 ? x + i : x + 2 - i, y + 1 + i, 1, 5 - 2 * i, color, reveal);
}

struct Hit {
    std::string id;
    int x, y, w, h;
};

enum class Page { Main, Settings, Confirm };
enum class Step { Opening, Idle, Closing, PageOut, Grow, PageIn, Leaving };

struct Item {
    const char* id;
    const char* label;
    bool primary;
};

struct Hover {
    float t = 0.0f;
    float flash = 0.0f;
};

} // namespace

class PauseMenu : public IScript {
public:
    void OnStart() override {
        GameFlow::SetPaused(false);
        m_open = false;
        m_session = 0.0f;
        InputActions& input = InputService::Actions();
        input.BindKey("pause", Key::P);
        input.BindKey("pause_esc", Key::Escape);
    }

    void OnDestroy() override {
        // Si la escena se recarga con la pausa puesta, el audio no puede quedar
        // en pausa para la siguiente.
        if (m_open) ResumeSounds();
        GameFlow::SetPaused(false);
    }

    void OnUpdate(float dt) override {
        InputActions& input = InputService::Actions();
        const bool playing = GameFlow::Current() == GameFlow::Stage::Playing;
        const bool pressP = input.Pressed("pause");
        const bool pressEsc = input.Pressed("pause_esc");

        if (!m_open) {
            if (playing) m_session += dt;
            if (!playing || !(pressP || (pressEsc && Views::AtHome()))) return;
            Open();
        } else if ((pressP || pressEsc) && m_step == Step::Idle) {
            if (m_page != Page::Main) {
                Sfx::Play("menu_click");
                SetPage(Page::Main);
            } else {
                Close();
            }
        }

        m_t += dt;
        m_time += dt;
        m_saved = std::max(m_saved - dt, 0.0f);
        Advance();
        if (!m_open) return;

        Pointer::BlockThisFrame();
        Draw(dt);
    }

private:
    void Begin(Step step) {
        m_step = step;
        m_t = 0.0f;
    }

    void Open() {
        m_open = true;
        m_page = Page::Main;
        m_grow = 0.0f;
        m_time = 0.0f;
        m_hover.clear();
        for (Hover& h : m_buttons) h = Hover{};
        Begin(Step::Opening);
        GameFlow::SetPaused(true);
        HoldSounds();
        Sfx::Play("pause_in");
        Log::Info(L"[r7] pausa");
    }

    void Close() {
        Sfx::Play("pause_out");
        Begin(Step::Closing);
    }

    // Solo se anota lo que se paro AQUI: algo que ya estaba en pausa antes no
    // se puede reanudar al cerrar el menu.
    void HoldSounds() {
        m_held.clear();
        for (const AudioVoiceInfo& voice : AudioService::Mixer().ActiveVoices()) {
            if (voice.paused) continue;
            AudioService::SetVoicePaused(voice.id, true);
            m_held.push_back(voice.id);
        }
    }

    void ResumeSounds() {
        for (VoiceId id : m_held) AudioService::SetVoicePaused(id, false);
        m_held.clear();
    }

    void SetPage(Page page) {
        if (page == m_page) return;
        m_next = page;
        m_hover.clear();
        Begin(Step::PageOut);
    }

    bool Resizes() const { return m_next == Page::Settings || m_page == Page::Settings; }

    // Los cambios de fase. Los valores de cada fase se leen en `Draw`.
    void Advance() {
        switch (m_step) {
            case Step::Opening:
                if (m_t >= 0.8f) Begin(Step::Idle);
                break;
            case Step::Closing:
                if (m_t >= 0.32f) {
                    m_open = false;
                    GameFlow::SetPaused(false);
                    ResumeSounds();
                }
                break;
            case Step::PageOut:
                if (m_t >= 0.14f) {
                    m_resize = Resizes();
                    m_from = m_page;
                    m_page = m_next;
                    for (Hover& h : m_buttons) h = Hover{};
                    if (m_resize) {
                        // Mientras crece, el marco sigue siendo el de la pagina
                        // que se va: `m_page` ya es la nueva, pero no se dibuja.
                        Begin(Step::Grow);
                    } else {
                        Begin(Step::PageIn);
                    }
                }
                break;
            case Step::Grow: {
                const float k = QuartInOut(Saturate(m_t / 0.32f));
                m_grow = m_page == Page::Settings ? k : 1.0f - k;
                if (m_t >= 0.32f) Begin(Step::PageIn);
                break;
            }
            case Step::PageIn:
                if (m_t >= 0.55f) Begin(Step::Idle);
                break;
            case Step::Leaving:
                // 0,8 de fundido y 0,25 en negro antes de recargar.
                if (m_t >= 1.05f && !m_loaded) {
                    m_loaded = true;
                    // Con el audio en marcha antes de recargar: la escena nueva
                    // arranca su musica sobre un mezclador vivo.
                    ResumeSounds();
                    Log::Info(L"[r7] pausa: de vuelta al menu principal");
                    GameFlow::SkipBootNextTime();
                    SceneService::LoadScene("Escena Principal");
                }
                break;
            case Step::Idle: break;
        }
    }

    std::vector<Item> Items() const {
        if (m_page == Page::Main)
            return {{"resume", "RESUME", true}, {"settings", "SETTINGS", false}, {"menu", "MAIN MENU", false}};
        if (m_page == Page::Settings) return {{"back", "BACK", false}};
        return {{"confirm", "CONFIRM", true}, {"cancel", "CANCEL", false}};
    }

    void Draw(float dt) {
        UiDrawList& ui = UiService::Frame();
        const int sw = (int)UiService::Width();
        const int sh = (int)UiService::Height();

        float backdrop = 1.0f, frame = 1.0f, header = 1.0f, body = 1.0f;
        float shown[3] = {1.0f, 1.0f, 1.0f};
        switch (m_step) {
            case Step::Opening:
                backdrop = Sine(Span(m_t, 0.0f, 0.22f));
                frame = QuartOut(Span(m_t, 0.0f, 0.38f));
                header = Sine(Span(m_t, 0.18f, 0.45f));
                body = Sine(Span(m_t, 0.28f, 0.35f));
                for (int i = 0; i < 3; ++i) shown[i] = Sine(Span(m_t, 0.34f + i * 0.08f, 0.3f));
                break;
            case Step::Closing:
                for (float& s : shown) s = 1.0f - Sine(Span(m_t, 0.0f, 0.14f));
                body = 1.0f - Span(m_t, 0.0f, 0.14f);
                header = 1.0f - Span(m_t, 0.04f, 0.18f);
                frame = 1.0f - QuartIn(Span(m_t, 0.08f, 0.22f));
                backdrop = 1.0f - Span(m_t, 0.12f, 0.2f);
                break;
            case Step::PageOut:
                for (float& s : shown) s = 1.0f - Sine(Span(m_t, 0.0f, 0.14f));
                body = 1.0f - Span(m_t, 0.0f, 0.14f);
                if (Resizes()) header = body;
                break;
            case Step::Grow:
                header = body = 0.0f;
                for (float& s : shown) s = 0.0f;
                break;
            case Step::PageIn:
                if (m_resize) header = Sine(Span(m_t, 0.0f, 0.35f));
                body = Sine(Span(m_t, 0.0f, 0.3f));
                for (int i = 0; i < 3; ++i) shown[i] = Sine(Span(m_t, 0.08f + i * 0.08f, 0.28f));
                break;
            default: break;
        }
        // Cambio de pestana: el cuerpo vuelve a materializarse.
        if (m_step == Step::Idle && m_tabT < 0.2f) body = Sine(Saturate(m_tabT / 0.2f));
        m_tabT += dt;

        // La escena oscurecida, con lineas de barrido en las filas pares.
        ui.AddRect(UiRect{0, 0, (float)sw, (float)sh}, UiColor{0, 0, 0, 0.62f * backdrop});
        for (int y = 0; y < sh; y += 2) ui.AddRect(UiRect{0, (float)y, (float)sw, 1.0f}, UiColor{0, 0, 0, 0.1f * backdrop});

        // El marco: 156x108, o 212x150 en SETTINGS, siempre en pares.
        const int pw = (int)std::lround((156.0f + 56.0f * m_grow) / 2.0f) * 2;
        const int ph = (int)std::lround((108.0f + 42.0f * m_grow) / 2.0f) * 2;
        const int ox = (sw - pw) / 2;
        const int oy = (sh - ph) / 2;
        DrawFrame(ui, ox, oy, pw, ph, frame);

        const std::string title = m_page == Page::Settings ? "SETTINGS" : "PAUSED";
        Text(ui, title, ox + (pw - Width(title, 2, 2)) / 2, oy + 10, kTitle, header, 2, 2);
        for (int x = ox + 12; x < ox + pw - 12; x += 2) {
            Box(ui, x, oy + 41, 1, 1, kFrame, header);
            Box(ui, x, oy + ph - 16, 1, 1, kFrame, header);
        }

        InputActions& in = InputService::Actions();
        const int mx = (int)std::floor(in.CursorX());
        const int my = (int)std::floor(in.CursorY());
        const bool click = in.Pressed("pointer_click");
        const bool live = m_step == Step::Idle;

        if (m_step != Step::Grow) DrawBody(ui, ox, oy, pw, ph, body);
        if (m_step != Step::Grow && m_page == Page::Main) DrawObjective(ui, oy + ph + 6, body);

        const std::vector<Item> items = Items();
        const Item* pressed = nullptr;
        for (size_t i = 0; i < items.size() && m_step != Step::Grow; ++i) {
            const int y = oy + (m_page == Page::Main ? 47 + (int)i * 14 : m_page == Page::Confirm ? 60 + (int)i * 16 : 113);
            if (DrawButton(ui, items[i], m_buttons[i], ox + pw / 2, y, shown[i], live, mx, my, click, dt))
                pressed = &items[i];
        }

        if (live && m_page == Page::Settings) SettingsInput(mx, my, click, in.WheelDelta(), ox);

        if (pressed) {
            const std::string id = pressed->id;
            if (id == "resume") Close();
            else if (id == "settings") SetPage(Page::Settings);
            else if (id == "menu") SetPage(Page::Confirm);
            else if (id == "back" || id == "cancel") SetPage(Page::Main);
            else if (id == "confirm") {
                GameFlow::SelectFacility(anomaly::fase1::Active() ? 2 : 1);
                m_loaded = false;
                Begin(Step::Leaving);
            }
        }

        if (m_step == Step::Leaving) {
            const float x = Span(m_t, 0.0f, 0.8f);
            const float alpha = 1.0f - std::cos(x * 1.5707963f);
            UiService::Overlay().AddRect(UiRect{0, 0, (float)sw, (float)sh}, UiColor{0, 0, 0, alpha});
        }
    }

    // Primero se abre la linea (0..0,45) y despues se despliega el alto.
    void DrawFrame(UiDrawList& ui, int ox, int oy, int pw, int ph, float frame) const {
        if (frame <= 0.0f) return;
        const float openW = Smooth(0.0f, 0.45f, frame);
        const float openH = Smooth(0.45f, 1.0f, frame);
        const int w = std::max(2, (int)std::lround(pw * openW / 2.0f) * 2);
        const int h = std::max(1, (int)std::lround(ph * openH / 2.0f) * 2);
        const int x = ox + (pw - w) / 2;
        const int y = oy + (ph - h) / 2;
        Box(ui, x, y, w, h, UiColor{0.012f, 0.012f, 0.016f, 0.8f * openH}, 1.0f);
        const UiColor line = openH > 0.0f ? kFrame : kAccent;
        Box(ui, x, y, w, 1, line, 1.0f);
        if (h > 1) {
            Box(ui, x, y + h - 1, w, 1, line, 1.0f);
            Box(ui, x, y, 1, h, line, 1.0f);
            Box(ui, x + w - 1, y, 1, h, line, 1.0f);
        }
        if (h < 12) return;
        // Las esquinas naranjas, cuando el marco ya tiene alto.
        const UiColor c{kAccent.r, kAccent.g, kAccent.b, openH};
        for (int right = 0; right < 2; ++right) {
            for (int bottom = 0; bottom < 2; ++bottom) {
                const int cx = right ? x + w - 1 : x;
                const int cy = bottom ? y + h - 1 : y;
                Box(ui, right ? cx - 5 : cx, cy, 6, 1, c, 1.0f);
                Box(ui, cx, bottom ? cy - 5 : cy, 1, 6, c, 1.0f);
            }
        }
    }

    bool DrawButton(UiDrawList& ui, const Item& item, Hover& anim, int cx, int y, float reveal, bool live,
                    int mx, int my, bool click, float dt) {
        const std::string label = item.label;
        const int tw = Width(label);
        const int bx = cx - (tw + 28) / 2;
        const bool over = live && mx >= bx && mx < bx + tw + 28 && my >= y && my < y + 12;
        if (over && m_hover != item.id) {
            m_hover = item.id;
            Sfx::Play("menu_hover");
        } else if (!over && m_hover == item.id) {
            m_hover.clear();
        }
        anim.t = over ? std::min(anim.t + dt * 7.0f, 1.0f) : std::max(anim.t - dt * 7.0f, 0.0f);
        anim.flash = std::max(anim.flash - dt * 3.0f, 0.0f);
        const bool clicked = over && click;
        if (clicked) {
            anim.flash = 1.0f;
            Sfx::Play("menu_click");
        }

        // `ease(t, -2.0)` de Godot: entrada y salida suaves.
        const float e = anim.t < 0.5f ? 2.0f * anim.t * anim.t : 1.0f - 2.0f * (1.0f - anim.t) * (1.0f - anim.t);
        const UiColor color = Mix(Mix(item.primary ? kPrimaryIdle : kIdle, kTitle, e), kAccent, anim.flash);
        const int x0 = bx + 14;
        const int y0 = y + 1;
        Text(ui, label, x0, y0, color, reveal);
        if (e <= 0.01f) return clicked;

        const UiColor marker{kAccent.r, kAccent.g, kAccent.b, e};
        const int gap = (int)std::lround(5.0f - 3.0f * e);
        Arrow(ui, x0 - gap - 3, y0, 1, marker, reveal);
        Arrow(ui, x0 + tw + gap, y0, -1, marker, reveal);
        const int lw = (int)std::lround(tw * e / 2.0f) * 2;
        if (lw > 0) Box(ui, x0 + (tw - lw) / 2, y0 + kGlyphHeight + 2, lw, 1, marker, reveal);
        return clicked;
    }

    void DrawObjective(UiDrawList& ui, int top, float reveal) {
        const std::string& title = anomaly::fase1::ObjectiveTitle();
        if (title.empty() || reveal <= 0.0f) return;
        const std::string& body = anomaly::fase1::ObjectiveText();
        std::vector<std::string> lines;
        size_t at = 0;
        while (at < body.size()) {
            size_t end = std::min(body.size(), at + 56);
            if (end < body.size()) {
                const size_t space = body.rfind(' ', end);
                if (space != std::string::npos && space > at) end = space;
            }
            lines.push_back(body.substr(at, end - at));
            at = end;
            while (at < body.size() && body[at] == ' ') ++at;
        }
        const int pw = 310;
        const int ph = 20 + (int)lines.size() * 9;
        const int x = ((int)UiService::Width() - pw) / 2;
        const UiColor edge{kAccent.r, kAccent.g, kAccent.b, 0.55f};
        Box(ui, x, top, pw, ph, UiColor{0.0f, 0.0f, 0.0f, 0.35f}, reveal);
        Box(ui, x, top, 6, 1, edge, reveal);
        Box(ui, x, top, 1, 6, edge, reveal);
        Box(ui, x + pw - 6, top + ph - 1, 6, 1, edge, reveal);
        Box(ui, x + pw - 1, top + ph - 6, 1, 6, edge, reveal);
        Box(ui, x + 7, top + 7, 3, 3, kAccent, reveal);
        Text(ui, title, x + 15, top + 5, kAccent, reveal);
        int y = top + 17;
        for (const std::string& line : lines) {
            Text(ui, line, x + 15, y, kDim, reveal);
            y += 9;
        }
    }

    void DrawBody(UiDrawList& ui, int ox, int oy, int pw, int ph, float reveal) {
        const int y = oy + 29;
        if (m_page == Page::Settings) {
            DrawSettings(ui, ox, oy, pw, reveal);
        } else if (m_page == Page::Main) {
            // Parpadea como el REC de una camara, en pausa.
            const std::string text = "SIMULATION HALTED";
            const int x = ox + (pw - Width(text) - 6) / 2;
            if (std::fmod(m_time, 1.0f) < 0.6f) Box(ui, x, y + 2, 3, 3, kAccent, reveal);
            Text(ui, text, x + 6, y, Darker(kAccent, 0.15f), reveal);
        } else {
            const std::string ask = "RETURN TO MAIN MENU?";
            const std::string warn = "PROGRESS WILL BE LOST";
            Text(ui, ask, ox + (pw - Width(ask)) / 2, y, kAccent, reveal);
            Text(ui, warn, ox + (pw - Width(warn)) / 2, oy + 47, kDim, reveal);
        }

        const int fy = oy + ph - 11;
        char clock[16];
        const int secs = (int)m_session;
        std::snprintf(clock, sizeof(clock), "T+%02d:%02d", secs / 60, secs % 60);
        Text(ui, clock, ox + 10, fy, kDim, reveal);
        const bool saved = m_page == Page::Settings && m_saved > 0.0f;
        const std::string hint = saved ? "SAVED" : m_page == Page::Main ? "[ESC] RESUME" : "[ESC] BACK";
        Text(ui, hint, ox + pw - 10 - Width(hint), fy, saved ? kAccent : kDim, reveal);
    }

    // 10 SETTINGS (x2), 28 pestanas, 41 separador, 49.. filas, 101 descripcion.
    void DrawSettings(UiDrawList& ui, int ox, int oy, int pw, float reveal) {
        m_hits.clear();
        int total = 0;
        for (const auto& tab : kTabs) total += Width(tab.name) + 8;
        const int gap = (pw - 24 - total) / (kTabCount - 1);
        int x = ox + 12;
        for (int i = 0; i < kTabCount; ++i) {
            const int w = Width(kTabs[i].name) + 8;
            const std::string id = "tab_" + std::to_string(i);
            m_hits.push_back({id, x, oy + 25, w, 14});
            UiColor color = kDim;
            if (i == m_tab) {
                color = kTitle;
                Box(ui, x + 2, oy + 37, w - 4, 1, kAccent, reveal);
            } else if (m_hover == id) {
                color = Mix(kTitle, kDim, 0.35f);
            }
            Text(ui, kTabs[i].name, x + 4, oy + 28, color, reveal);
            x += w + gap;
        }

        const int right = ox + pw - 14;
        const auto& tab = kTabs[m_tab];
        for (int i = 0; i < tab.count; ++i) {
            const Row& row = tab.rows[i];
            const int y = oy + kRowY + i * kRowStep;
            const bool hot = m_hover == row.id;
            m_hits.push_back({row.id, ox + 8, y - 3, pw - 16, kRowStep - 1});
            if (hot) {
                Box(ui, ox + 8, y - 3, pw - 16, kRowStep - 1, UiColor{1, 1, 1, 0.05f}, reveal);
                Arrow(ui, ox + 10, y, 1, kAccent, reveal);
            }
            Text(ui, row.label, ox + 18, y, hot ? kTitle : Mix(kTitle, kDim, 0.45f), reveal);

            const int value = Settings::Get(row.id);
            if (row.kind == 'l') {
                const int bx = right - (10 * (kSegW + 1) - 1);
                for (int s = 0; s < 10; ++s)
                    Box(ui, bx + s * (kSegW + 1), y, kSegW, kGlyphHeight, s < value ? kAccent : Darker(kFrame, 0.4f), reveal);
                const std::string pct = std::to_string(value * 10) + "%";
                Text(ui, pct, bx - 4 - Width(pct), y, kDim, reveal);
                continue;
            }
            static const char* const kOnOff[] = {"ON", "OFF"};
            static const char* const kQuality[] = {"HIGH", "MED", "FAST"};
            const bool graphics = row.kind == 'g';
            const char* const* opts = graphics ? kQuality : kOnOff;
            const int count = graphics ? 3 : 2;
            const int active = graphics ? 2 - std::clamp(value, 0, 2) : (value ? 0 : 1);
            int cx = right;
            for (int o = count - 1; o >= 0; --o) {
                const int tw = Width(opts[o]);
                cx -= tw + (o == count - 1 ? 0 : 8);
                Text(ui, opts[o], cx, y, o == active ? kAccent : Darker(kDim, 0.25f), reveal);
                if (o == active) Box(ui, cx, y + kGlyphHeight + 1, tw, 1, kAccent, reveal);
            }
        }

        if (const Row* row = FindRow(m_hover)) Text(ui, row->desc, ox + (pw - Width(row->desc)) / 2, oy + 101, kDim, reveal);
    }

    const Row* FindRow(const std::string& id) const {
        const auto& tab = kTabs[m_tab];
        for (int i = 0; i < tab.count; ++i)
            if (id == tab.rows[i].id) return &tab.rows[i];
        return nullptr;
    }

    void SettingsInput(int mx, int my, bool click, float wheel, int ox) {
        std::string over;
        for (const Hit& h : m_hits)
            if (mx >= h.x && mx < h.x + h.w && my >= h.y && my < h.y + h.h) over = h.id;
        const bool wasMine = FindRow(m_hover) || m_hover.rfind("tab_", 0) == 0;
        if (!over.empty()) {
            if (over != m_hover) Sfx::Play("menu_hover");
            m_hover = over;
        } else if (wasMine) {
            m_hover.clear();
        }
        if (over.empty()) return;

        const Row* row = FindRow(over);
        if (wheel != 0.0f && row && row->kind == 'l') {
            const int before = Settings::Get(over);
            Settings::Set(over, std::clamp(before + (wheel > 0.0f ? 1 : -1), 0, Settings::kLevelMax));
            if (Settings::Get(over) != before) {
                Sfx::Play("menu_hover");
                m_saved = 0.9f;
            }
        }
        if (!click) return;
        if (over.rfind("tab_", 0) == 0) {
            const int tab = over[4] - '0';
            if (tab == m_tab) return;
            m_tab = tab;
            m_tabT = 0.0f;
            Sfx::Play("menu_click");
            return;
        }
        if (!row) return;
        const int value = Settings::Get(over);
        if (row->kind == 't') {
            Settings::Toggle(over);
        } else if (row->kind == 'g') {
            Settings::Set(over, (value + 2) % 3); // HIGH -> MED -> FAST -> HIGH
        } else {
            const int bx = ox + (int)std::lround((156.0f + 56.0f * m_grow) / 2.0f) * 2 - 14 - (10 * (kSegW + 1) - 1);
            if (mx < bx - 2 || mx >= bx + 10 * (kSegW + 1) + 1) return;
            int level = std::clamp((mx - bx) / (kSegW + 1), 0, 9) + 1;
            if (level == 1 && value == 1) level = 0; // el primero, ya en 1, silencia
            Settings::Set(over, level);
        }
        m_saved = 0.9f;
        Sfx::Play("menu_click");
    }

    bool m_open = false;
    bool m_loaded = false;
    bool m_resize = false;
    Page m_page = Page::Main;
    Page m_next = Page::Main;
    Page m_from = Page::Main;
    Step m_step = Step::Idle;
    float m_t = 0.0f;
    float m_time = 0.0f;
    float m_session = 0.0f;
    float m_grow = 0.0f;
    float m_saved = 0.0f;
    float m_tabT = 1.0f;
    int m_tab = 0;
    std::string m_hover;
    Hover m_buttons[3];
    std::vector<Hit> m_hits;
    std::vector<VoiceId> m_held;
};

STRACE_REGISTER_SCRIPT(PauseMenu)

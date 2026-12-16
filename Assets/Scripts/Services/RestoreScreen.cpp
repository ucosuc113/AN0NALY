#include "RestoreScreen.h"

#include "GameFlow.h"
#include "Sfx.h"
#include "Engine/Scene/SceneService.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/GameTime.h"
#include "Engine/Gameplay/Tween.h"
#include "Engine/Text.h"
#include "Engine/UI/PixelFont.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace strace;

namespace anomaly {

namespace {

const UiColor kPhosphor = UiColor::Rgb(1.0f, 0.66f, 0.12f);

struct Line {
    std::string text;
    int tone = 1; // 2 = titular, mas claro
};

struct State {
    bool visible = false;
    bool finished = false;
    float fade = 0.0f;
    float progress = -1.0f;
    float time = 0.0f;
    std::vector<Line> lines;
    int generation = 0;
};

State& Get() {
    static State s;
    return s;
}

void Type(const std::string& text, int tone) {
    State& s = Get();
    s.lines.push_back({text, tone});
    if (!text.empty()) Sfx::Play("crt_type", -6.0f, Sfx::Rand(0.95f, 1.08f));
    if (text.size() >= 2 && text.compare(text.size() - 2, 2, "OK") == 0) Sfx::Play("crt_ok", -4.0f);
}

} // namespace

Co RestoreScreen::Play(std::string headline) {
    State& s = Get();
    const int gen = ++s.generation;
    s.visible = true;
    s.finished = false;
    s.lines.clear();
    s.progress = -1.0f;
    s.fade = 0.0f;
    co_await TweenTo(&s.fade, 1.0f, 1.2f);
    co_await WaitSeconds(0.8f);
    struct Step {
        std::string text;
        int tone;
        float wait;
    };
    const Step first[] = {{headline, 2, 0.6f},
                          {"", 1, 0.3f},
                          {"> FACILITY INTEGRITY ..... LOST", 1, 0.5f},
                          {"> RESTORING FACILITY", 1, 0.2f}};
    for (const Step& st : first) {
        if (gen != s.generation) co_return;
        Type(st.text, st.tone);
        co_await WaitSeconds(st.wait);
    }
    s.progress = 0.0f;
    co_await TweenTo(&s.progress, 1.0f, 3.0f).Trans(Transition::Sine);
    s.progress = -1.0f;
    const Step second[] = {{"> REBUILDING CONTAINMENT .. OK", 1, 0.35f},
                           {"> RESEEDING LASER ARRAY ... OK", 1, 0.35f},
                           {"> RESETTING CORE .......... OK", 1, 0.5f},
                           {"", 1, 0.2f},
                           {"FACILITY READY.", 2, 1.4f}};
    for (const Step& st : second) {
        if (gen != s.generation) co_return;
        Type(st.text, st.tone);
        co_await WaitSeconds(st.wait);
    }
    s.finished = true;
    if (GameFlow::Wanted()) {
        // Como el original: la escena se recarga y la partida empieza directo,
        // con su golpe de luces, sin monitor ni menu.
        Log::Info(L"[restore] fin del ciclo: se recarga la escena y se entra directo");
        GameFlow::DirectStartNextTime();
        SceneService::LoadScene("Escena Principal");
        co_return;
    }
    // Solo se llega aqui con un atajo de desarrollo puesto (sin monitor ni menu
    // no hay a donde volver): se avisa y la pantalla se queda.
    Log::Warn(L"[restore] fin del ciclo: corrida de desarrollo, no se recarga la escena.");
}

bool RestoreScreen::Visible() { return Get().visible; }
bool RestoreScreen::Finished() { return Get().finished; }

void RestoreScreen::Reset() {
    State& s = Get();
    ++s.generation;
    s.visible = false;
    s.finished = false;
    s.fade = 0.0f;
    s.progress = -1.0f;
    s.lines.clear();
}

void RestoreScreen::Update(float dt) {
    if (Get().visible) Get().time += dt;
}

void RestoreScreen::Draw(UiDrawList& ui, float width, float height) {
    const State& s = Get();
    if (!s.visible) return;
    ui.AddRect(UiRect{0.0f, 0.0f, width, height}, UiColor::Rgba(0.0f, 0.0f, 0.0f, s.fade));
    if (s.fade < 1.0f) return;
    const float x = std::floor(width * 0.5f) - 90.0f;
    float y = std::floor(height * 0.5f) - 36.0f;
    const UiColor bright{kPhosphor.r + (1.0f - kPhosphor.r) * 0.45f, kPhosphor.g + (1.0f - kPhosphor.g) * 0.45f,
                         kPhosphor.b + (1.0f - kPhosphor.b) * 0.45f, 1.0f};
    const UiColor dark{kPhosphor.r * 0.5f, kPhosphor.g * 0.5f, kPhosphor.b * 0.5f, 1.0f};
    for (const Line& l : s.lines) {
        ui.AddText(x, y, l.text, l.tone == 2 ? bright : kPhosphor);
        y += 10.0f;
    }
    if (s.progress >= 0.0f) {
        constexpr float w = 150.0f;
        ui.AddRect(UiRect{x, y + 2.0f, w, 1.0f}, dark);
        ui.AddRect(UiRect{x, y + 8.0f, w, 1.0f}, dark);
        ui.AddRect(UiRect{x, y + 3.0f, std::floor(w * s.progress), 5.0f}, kPhosphor);
        char pct[8];
        std::snprintf(pct, sizeof pct, "%3d%%", static_cast<int>(s.progress * 100.0f));
        ui.AddText(x + w + 6.0f, y + 1.0f, pct, kPhosphor);
    } else if (std::fmod(s.time, 0.5f) < 0.25f) {
        ui.AddRect(UiRect{x, y, 5.0f, 7.0f}, kPhosphor);
    }
}

} // namespace anomaly

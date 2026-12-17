#include "ViewTravel.h"
#include "Accent.h"

#include "GameFlow.h"
#include "Pointer.h"
#include "Settings.h"
#include "Sfx.h"
#include "ViewTransitionShader.h"
#include "Views.h"

#include "Engine/UI/UiService.h"

#include <algorithm>
#include <cmath>

using namespace strace;

namespace anomaly::view_travel {

namespace {

constexpr float kCover = 0.42f, kHold = 0.12f, kUncover = 0.5f;

enum class Phase { Idle, Cover, Hold, Uncover };

struct State {
    Phase phase = Phase::Idle;
    float t = 0.0f;
    std::string to;
} g;

float SineInOut(float t) { return 0.5f - 0.5f * std::cos(std::clamp(t, 0.0f, 1.0f) * 3.14159265f); }

void Cells(float progress, bool uncovering) {
    UiDrawList& ui = UiService::Frame();
    const int width = static_cast<int>(UiService::Width()), height = static_cast<int>(UiService::Height());
    const float spark = Settings::On("reduce_flashing") ? 0.25f : 1.0f;
    for (int y = 0; y < height; ++y) {
        int from = 0;
        float run = -1.0f;
        for (int x = 0; x <= width; ++x) {
            float glow = -1.0f;
            if (x < width) {
                float value = 0.0f;
                if (view_shader::Fragment(x, y, UiService::Width(), UiService::Height(), progress, uncovering, value))
                    glow = value;
            }
            if (glow == run) continue;
            if (run >= 0.0f) {
                const float lit = run * spark;
                ui.AddRect(UiRect{static_cast<float>(from), static_cast<float>(y), static_cast<float>(x - from), 1.0f},
                           UiColor{accent::Slot().r * lit, accent::Slot().g * lit, accent::Slot().b * lit, 1.0f});
            }
            run = glow;
            from = x;
        }
    }
}

}

void Go(const std::string& view) {
    if (Views::Cinematic()) return;
    if (g.phase != Phase::Idle || Views::Current() == view || !Views::Has(view)) return;
    g = {Phase::Cover, 0.0f, view};
    Sfx::Play("view_close");
}

void Back() {
    if (!Views::Cinematic()) Go(Views::ParentOf(Views::Current()));
}

bool Busy() { return g.phase != Phase::Idle; }

void Draw(float dt) {
    if (g.phase == Phase::Idle) return;
    if (!Views::Ready()) {
        g.phase = Phase::Idle;
        return;
    }
    if (!GameFlow::Paused()) g.t += dt;
    Pointer::BlockThisFrame();

    switch (g.phase) {
        case Phase::Cover:
            if (g.t >= kCover) {
                if (!Views::Cinematic()) Views::GoTo(g.to);
                g.phase = Phase::Hold;
                g.t = 0.0f;
                Cells(1.0f, false);
            } else {
                Cells(SineInOut(g.t / kCover), false);
            }
            break;
        case Phase::Hold:
            Cells(1.0f, false);
            if (g.t >= kHold) {
                g.phase = Phase::Uncover;
                g.t = 0.0f;
                Sfx::Play("view_open");
            }
            break;
        case Phase::Uncover:
            Cells(1.0f - SineInOut(g.t / kUncover), true);
            if (g.t >= kUncover) g.phase = Phase::Idle;
            break;
        case Phase::Idle: break;
    }
}

}

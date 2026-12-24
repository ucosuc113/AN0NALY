#include "CinematicSkip.h"

#include "GameFlow.h"
#include "Music.h"
#include "RestoreScreen.h"
#include "SafeArea.h"
#include "Sfx.h"
#include "Views.h"
#include "../View/facility2/finales/Finales.h"
#include "Engine/Audio/AudioService.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Input/InputService.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiService.h"

#include <algorithm>
#include <cmath>

using namespace strace;

namespace anomaly {

namespace {

constexpr float kHoldSeconds = 3.0f;
constexpr float kStep = 1.0f / 30.0f;
constexpr int kSteps = 12;
constexpr float kClockRate = 30.0f;
constexpr float kLimitSeconds = 30.0f;
constexpr float kWidth = 45.0f;
constexpr float kHeight = 13.0f;
constexpr int kRingDots = 32;

enum class Stage { Idle, Blackout, Running, Reveal };

struct SkipState {
    Stage stage = Stage::Idle;
    float hold = 0.0f;
    float appear = 0.0f;
    float fade = 0.0f;
    float time = 0.0f;
    float ran = 0.0f;
    float sfxDb = 0.0f;
    bool muted = false;
    bool latched = false;
    bool hover = false;
};

SkipState& State() {
    static SkipState state;
    return state;
}

bool Running() { return Views::Cinematic() && !RestoreScreen::Visible() && !finales::Locked(); }

UiRect ButtonRect() {
    const SafeArea safe = SafeArea::Get();
    return UiRect{safe.right - kWidth - 8.0f, safe.bottom - kHeight - 1.0f, kWidth, kHeight};
}

void Unmute() {
    SkipState& s = State();
    if (!s.muted) return;
    AudioService::SetBusVolumeDb(AudioBus::Sfx, s.sfxDb);
    s.muted = false;
}

UiColor Heat(float t, float alpha) {
    const float white = std::clamp((t - 0.65f) / 0.35f, 0.0f, 1.0f);
    return UiColor{1.0f, 0.52f + 0.46f * white, 0.14f + 0.78f * white, alpha};
}

void DrawChevron(UiDrawList& ui, float x, float y, const UiColor& color) {
    for (int i = 0; i < 3; ++i) {
        const float column = static_cast<float>(i);
        ui.AddRect(UiRect{x + column, y + column, 1.0f, 5.0f - 2.0f * column}, color);
    }
}

void DrawButton(UiDrawList& ui) {
    const SkipState& s = State();
    const float progress = std::clamp(s.hold / kHoldSeconds, 0.0f, 1.0f);
    const float a = s.appear * (s.hover || s.hold > 0.0f ? 1.0f : 0.5f);
    const UiRect r = ButtonRect();
    const float cx = r.x + 6.0f;
    const float cy = r.y + 6.0f;

    const float lit = progress * static_cast<float>(kRingDots);
    for (int i = 0; i < kRingDots; ++i) {
        const float angle = 6.2831853f * static_cast<float>(i) / static_cast<float>(kRingDots) - 1.5707963f;
        const float px = std::floor(cx + std::cos(angle) * 5.5f + 0.5f);
        const float py = std::floor(cy + std::sin(angle) * 5.5f + 0.5f);
        const UiColor color = static_cast<float>(i) < lit ? Heat(progress, a) : UiColor{0.46f, 0.54f, 0.62f, 0.45f * a};
        ui.AddRect(UiRect{px, py, 1.0f, 1.0f}, color);
    }

    const UiColor ink = progress > 0.0f ? Heat(progress, a) : UiColor{0.96f, 0.95f, 0.92f, a};
    DrawChevron(ui, cx - 2.0f, cy - 2.0f, ink);
    DrawChevron(ui, cx + 1.0f, cy - 2.0f, ink);
    ui.AddText(r.x + 16.0f, r.y + 3.0f, progress > 0.0f ? "SKIP" : "SPACE", ink, 1);
}

}

void CinematicSkip::Install() {
    InputActions& in = InputService::Actions();
    in.BindKey("skip_cinematic_key", Key::Space);
    in.BindMouseButton("skip_cinematic_mouse", MouseButton::Left);
}

void CinematicSkip::Reset() {
    Unmute();
    State() = SkipState{};
}

bool CinematicSkip::Active() { return State().stage == Stage::Running; }

float CinematicSkip::Rate() { return Active() ? kClockRate : 1.0f; }

void CinematicSkip::Update(float deltaTime, GameObject* owner) {
    SkipState& s = State();
    s.time += deltaTime;

    InputActions& in = InputService::Actions();
    const UiRect r = ButtonRect();
    const float mx = in.CursorX();
    const float my = in.CursorY();
    s.hover = mx >= r.x && mx < r.x + r.width && my >= r.y && my < r.y + r.height;

    const bool key = in.Held("skip_cinematic_key");
    const bool mouse = in.Held("skip_cinematic_mouse");
    if (!key && !mouse) s.latched = false;

    switch (s.stage) {
    case Stage::Idle: {
        const bool available = Running() && !GameFlow::Paused();
        s.appear = std::clamp(s.appear + (available ? deltaTime : -deltaTime) / 0.35f, 0.0f, 1.0f);
        const bool holding = available && !s.latched && (key || (mouse && s.hover));
        s.hold = holding ? s.hold + deltaTime : std::max(0.0f, s.hold - deltaTime * 4.0f);
        if (s.hold >= kHoldSeconds) {
            s.stage = Stage::Blackout;
            s.latched = true;
            s.ran = 0.0f;
            Sfx::Play("lever_clack", -8.0f);
        }
        break;
    }
    case Stage::Blackout:
        s.fade = std::min(1.0f, s.fade + deltaTime / 0.35f);
        if (s.fade >= 1.0f) {
            s.sfxDb = AudioService::BusVolumeDb(AudioBus::Sfx);
            AudioService::SetBusVolumeDb(AudioBus::Sfx, -60.0f);
            s.muted = true;
            s.stage = Stage::Running;
        }
        break;
    case Stage::Running:
        if (GameFlow::Paused()) break;
        s.ran += deltaTime;
        for (int i = 0; i < kSteps && Running(); ++i) {
            if (Music::TrackLive()) Music::ShiftTrackClock(Music::TrackClockShift() + kStep);
            CoroutineScheduler::Update(kStep);
        }
        if (!Running() || s.ran > kLimitSeconds) {
            if (Music::TrackLive()) StartCoroutine(Music::StopTrack(0.3f), owner);
            Unmute();
            s.stage = Stage::Reveal;
        }
        break;
    case Stage::Reveal:
        s.fade = std::max(0.0f, s.fade - deltaTime / 0.6f);
        if (s.fade <= 0.0f) {
            s.stage = Stage::Idle;
            s.hold = 0.0f;
            s.appear = 0.0f;
        }
        break;
    }
}

void CinematicSkip::Draw(UiDrawList& ui, float width, float height) {
    const SkipState& s = State();
    if (s.stage == Stage::Idle) {
        if (s.appear > 0.0f && !GameFlow::Paused()) DrawButton(ui);
        return;
    }
    ui.AddRect(UiRect{0.0f, 0.0f, width, height}, UiColor{0.0f, 0.0f, 0.0f, s.fade});
    if (s.fade < 0.6f) return;

    const char* const label = "SKIPPING SEQUENCE";
    const float x = std::floor((width - static_cast<float>(MeasureTextWidth(label, 1))) * 0.5f);
    const float y = std::floor(height * 0.5f) - 8.0f;
    ui.AddText(x, y, label, UiColor{0.96f, 0.95f, 0.92f, s.fade}, 1);
    const float middle = std::floor(width * 0.5f);
    for (int i = 0; i < 9; ++i) {
        const float wave = 0.5f + 0.5f * std::sin(s.time * 9.0f - static_cast<float>(i) * 0.7f);
        ui.AddRect(UiRect{middle - 34.0f + static_cast<float>(i) * 8.0f, y + 14.0f, 4.0f, 2.0f},
                   Heat(wave, s.fade * (0.2f + 0.8f * wave)));
    }
}

}

#pragma once

#include "../../Services/Accent.h"
#include "../../Data/MapBitmap2.h"
#include "../../Services/GameFlow.h"
#include "../../Services/Sfx.h"
#include "../../Services/ViewTravel.h"
#include "Fase1.h"
#include "../../Services/Views.h"
#include "Fase2.h"
#include "Fase3.h"
#include "../../Services/CinematicSkip.h"
#include "Engine/Input/InputService.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiDrawList.h"
#include "Engine/UI/UiService.h"
#include "Fase4.h"
#include <DirectXMath.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace anomaly::mapa2 {

struct Block {
    float x0, z0, x1, z1;
    int group;
};

struct Spot {
    const char* id;
    const char* label;
    int group;
    DirectX::XMFLOAT3 eye;
    DirectX::XMFLOAT3 target;
};

inline const char* const kGroups[] = {"CONTROL ROOM", "EMERGENCY ROOM", "POWER ROOM", "CORRIDORS", "COOLING ROOM"};

inline const Block kBlocks[] = {
    {-2.5f, -13.1f, 2.5f, -2.02f, 0},
    {-2.5f, -16.1f, 2.5f, -13.12f, 1},
    {-7.7f, -12.7f, -2.52f, -7.7f, 2},
    {2.53f, -11.34f, 56.09f, -9.66f, 3},
    {54.51f, -9.75f, 56.09f, -1.11f, 3},
    {45.7f, -1.1f, 74.3f, 4.14f, 4},
};
inline constexpr int kBlockCount = sizeof(kBlocks) / sizeof(kBlocks[0]);

inline const Spot kSpots[] = {
    {"Room", "ROOM VIEW", 0, {0.0f, 0.50f, -9.0f}, {0.0f, -0.22f, -3.0f}},
    {"Rear", "REAR VIEW", 0, {0.0f, 0.45f, -4.4f}, {0.0f, 0.1f, -12.0f}},
    {"EmergenciaSala", "EMERGENCY ROOM", 1, {-1.8f, 0.45f, -13.6f}, {1.5f, 0.1f, -15.2f}},
    {"PotenciaSala", "POWER ROOM", 2, {-7.0f, 0.45f, -10.6f}, {-4.6f, 0.05f, -8.0f}},
    {"Puerta", "DOOR", 3, {3.6f, 0.42f, -10.5f}, {20.0f, 0.2f, -10.5f}},
    {"Pasillo", "CORRIDOR", 3, {30.0f, 0.42f, -10.5f}, {46.0f, 0.2f, -10.5f}},
    {"Esquina", "CORNER", 3, {55.3f, 0.42f, -10.5f}, {55.3f, 0.2f, -3.0f}},
    {"RefriEntrada", "COOLING ENTRY", 4, {55.3f, 0.45f, -0.7f}, {55.3f, 0.2f, 3.5f}},
};
inline constexpr int kSpotCount = sizeof(kSpots) / sizeof(kSpots[0]);

inline const Spot kViews[] = {
    {"Mesa", "DESK", 0, {0.0f, 0.30f, -4.05f}, {0.0f, -0.28f, -2.05f}},
    {"Monitores", "MONITORS", 0, {0.0f, 0.60f, -4.6f}, {0.0f, 0.72f, -2.42f}},
    {"Inyectores", "INJECTORS", 0, {0.15f, 0.37f, -5.45f}, {-2.35f, 0.25f, -5.45f}},
    {"Imanes", "MAGNETS", 0, {-0.1f, 0.30f, -7.07f}, {2.35f, 0.25f, -7.07f}},
    {"General", "GENERAL PANEL", 0, {0.8f, 0.25f, -11.2f}, {1.25f, 0.15f, -12.94f}},
    {"Emergencia", "EMERGENCY PANEL", 1, {-0.6f, 0.2f, -15.15f}, {2.3f, 0.15f, -15.15f}},
    {"Potencia", "POWER SCREEN", 2, {-4.6f, 0.2f, -11.0f}, {-3.55f, 0.15f, -7.92f}},
    {"Bombas", "PUMPS", 4, {53.2f, 0.15f, 1.3f}, {53.2f, -0.3f, 3.5f}},
    {"RefriMonitores", "COOLING MONITORS", 4, {54.2f, 0.75f, 1.2f}, {54.2f, 0.8f, 3.56f}},
};
inline constexpr int kViewCount = sizeof(kViews) / sizeof(kViews[0]);

inline constexpr float kMinX = -8.5f;
inline constexpr float kMaxZ = 5.0f;
inline constexpr float kScale = 4.8f;
inline constexpr float kOriginX = 13.0f;
inline constexpr float kOriginY = 28.0f;

inline constexpr int kTopEnd = 26;
inline constexpr int kMidEnd = 138;
inline constexpr float kMidCenter = 82.0f;
inline constexpr float kMidHalf = 56.0f;
inline constexpr float kSlide = 26.0f;
inline constexpr float kOpenTime = 0.7f;
inline constexpr float kCloseTime = 0.35f;

struct State {
    bool open = false;
    bool resume = false;
    float reveal = 0.0f;
    float time = 0.0f;
    int group = 0;
    int lastHover = -1;
};

inline State& St() {
    static State state;
    return state;
}

inline float Saturate(float v) { return std::clamp(v, 0.0f, 1.0f); }
inline float Span(float v, float start, float len) { return Saturate((v - start) / len); }
inline float QuartOut(float v) {
    const float k = 1.0f - v;
    return 1.0f - k * k * k * k;
}
inline float Sine(float v) { return 0.5f - 0.5f * std::cos(v * 3.14159265f); }

inline int FindSpot(const std::string& id) {
    for (int i = 0; i < kSpotCount; ++i) {
        if (id == kSpots[i].id) return i;
    }
    return -1;
}

inline const std::string& GuidePlace() {
    const std::string& fourth = anomaly::fase4::GuidePlace();
    if (!fourth.empty()) return fourth;
    const std::string& third = anomaly::fase3::GuidePlace();
    if (!third.empty()) return third;
    const std::string& second = anomaly::fase2::GuidePlace();
    return second.empty() ? anomaly::fase1::GuidePlace() : second;
}
inline bool IsPlace(const std::string& view) { return FindSpot(view) >= 0; }

inline bool IsOpen() { return St().open; }

inline bool CanOpen() {
    return !St().open && GameFlow::Current() == GameFlow::Stage::Playing && !GameFlow::Paused() &&
           Views::Ready() && !Views::Cinematic() && !view_travel::Busy();
}

inline void Tick() {
    State& s = St();
    if (!s.resume) return;
    s.resume = false;
    if (GameFlow::Current() == GameFlow::Stage::Menu) GameFlow::Set(GameFlow::Stage::Playing);
}

inline void Show() {
    if (!CanOpen()) return;
    State& s = St();
    s.open = true;
    s.resume = false;
    s.reveal = 0.0f;
    s.time = 0.0f;
    s.lastHover = -1;
    const int cur = FindSpot(Views::Current());
    s.group = cur >= 0 ? kSpots[cur].group : 0;
    GameFlow::Set(GameFlow::Stage::Menu);
    Sfx::Play("menu_appear");
}

inline void Hide() {
    State& s = St();
    if (!s.open) return;
    s.open = false;
    s.resume = true;
    Sfx::Play("view_close", -3.0f);
}

inline void Reset() { St() = State{}; }

inline void Draw(float dt) {
    using strace::UiColor;
    using strace::UiRect;

    State& s = St();
    s.reveal = s.open ? std::min(s.reveal + dt / kOpenTime, 1.0f) : std::max(s.reveal - dt / kCloseTime, 0.0f);
    if (s.reveal <= 0.0f) return;
    s.time += dt;

    const float r = s.reveal;
    const float backdrop = Sine(Span(r, 0.0f, 0.3f));
    const float top = QuartOut(Span(r, 0.1f, 0.35f));
    const float mid = QuartOut(Span(r, 0.25f, 0.4f));
    const float midFade = Sine(Span(r, 0.25f, 0.3f));
    const float bot = QuartOut(Span(r, 0.45f, 0.4f));
    const float topOff = -std::round((1.0f - top) * kSlide);
    const float botOff = std::round((1.0f - bot) * kSlide);

    strace::UiDrawList& ui = strace::UiService::Frame();
    strace::InputActions& input = strace::InputService::Actions();
    const float W = strace::UiService::Width();
    const float H = strace::UiService::Height();
    const float cx = input.CursorX();
    const float cy = input.CursorY();
    const bool live = s.open && r >= 0.95f;

    const UiColor ice = accent::Slot();
    const UiColor iceDim{ice.r * 0.45f, ice.g * 0.45f, ice.b * 0.45f, 1.0f};
    const UiColor white{0.96f, 0.97f, 1.0f, 1.0f};
    const UiColor violet = accent::Slot();
    const UiColor ink{0.02f, 0.04f, 0.06f, 1.0f};
    auto tint = [&](const UiColor& c, float k, float al) { return UiColor{c.r, c.g, c.b, c.a * k * al}; };
    const int target = FindSpot(GuidePlace());
    const float gpulse = 0.5f + 0.5f * std::sin(s.time * 3.6f);
    const UiColor goldLine{1.0f, 0.80f, 0.30f, 1.0f};
    auto inside = [&](float x, float y, float w, float h) { return cx >= x && cx < x + w && cy >= y && cy < y + h; };

    ui.AddRect(UiRect{0.0f, 0.0f, W, H}, UiColor{0.01f, 0.02f, 0.035f, 0.9f * backdrop});

    const float pl = std::floor((W - static_cast<float>(mapart::kWidth)) * 0.5f);
    const float pt = std::floor((H - static_cast<float>(mapart::kHeight)) * 0.5f);

    const float half = kMidHalf * mid;
    for (const mapart::Run& run : mapart::kRuns) {
        const mapart::Color& c = mapart::kPalette[run.color];
        float y = pt + static_cast<float>(run.y);
        float al;
        if (run.y < kTopEnd) {
            y += topOff;
            al = top;
        } else if (run.y < kMidEnd) {
            if (std::fabs(static_cast<float>(run.y) + 0.5f - kMidCenter) > half) continue;
            al = midFade;
        } else {
            y += botOff;
            al = bot;
        }
        if (al <= 0.0f) continue;
        ui.AddRect(UiRect{pl + static_cast<float>(run.x), y, static_cast<float>(run.n), 1.0f},
                   UiColor{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f * al});
    }

    auto X = [&](float x) { return pl + std::round(kOriginX + (x - kMinX) * kScale); };
    auto Y = [&](float z) { return pt + std::round(kOriginY + (kMaxZ - z) * kScale); };

    ui.AddText(pl + 14.0f, pt + 12.0f + topOff, "FACILITY MAP", tint(ice, 1.0f, top));
    const std::string closeHint = "SPACE TO CLOSE";
    ui.AddText(pl + 411.0f - static_cast<float>(strace::MeasureTextWidth(closeHint)), pt + 12.0f + topOff, closeHint,
               tint(iceDim, 1.0f, top));
    ui.AddText(pl + kOriginX + 6.0f, pt + kOriginY + 10.0f, "N", tint(iceDim, 1.0f, midFade));
    ui.AddText(X(0.0f) + 8.0f, pt + kOriginY + 1.0f, "ACCELERATOR", tint(iceDim, 1.0f, midFade));
    ui.AddText(pl + kOriginX + 52.0f, pt + 128.0f, "10 M", tint(iceDim, 1.0f, midFade));

    int hoverGroup = -1;
    for (int i = 0; i < kBlockCount; ++i) {
        const Block& b = kBlocks[i];
        const float x0 = X(b.x0);
        const float x1 = X(b.x1);
        const float y0 = Y(b.z1);
        const float y1 = Y(b.z0);
        if (live && inside(x0 - 2.0f, y0 - 2.0f, x1 - x0 + 5.0f, y1 - y0 + 5.0f)) hoverGroup = b.group;
    }

    for (int i = 0; i < kBlockCount; ++i) {
        const Block& b = kBlocks[i];
        const float x0 = X(b.x0);
        const float x1 = X(b.x1);
        const float y0 = Y(b.z1);
        const float y1 = Y(b.z0);
        const bool selected = b.group == s.group;
        const bool hovered = b.group == hoverGroup;
        if (target >= 0 && kSpots[target].group == b.group) {
            ui.AddRect(UiRect{x0, y0, x1 - x0 + 1.0f, y1 - y0 + 1.0f}, tint(goldLine, 0.10f + 0.22f * gpulse, midFade));
            ui.AddRectOutline(UiRect{x0, y0, x1 - x0 + 1.0f, y1 - y0 + 1.0f}, tint(goldLine, 0.45f + 0.55f * gpulse, midFade), 1.0f);
        }
        if (selected) {
            ui.AddRect(UiRect{x0, y0, x1 - x0 + 1.0f, y1 - y0 + 1.0f}, tint(ice, 0.12f, midFade));
            ui.AddRectOutline(UiRect{x0, y0, x1 - x0 + 1.0f, y1 - y0 + 1.0f}, tint(white, 1.0f, midFade), 1.0f);
        } else if (hovered) {
            ui.AddRect(UiRect{x0, y0, x1 - x0 + 1.0f, y1 - y0 + 1.0f}, tint(ice, 0.07f, midFade));
            ui.AddRectOutline(UiRect{x0, y0, x1 - x0 + 1.0f, y1 - y0 + 1.0f}, tint(ice, 1.0f, midFade), 1.0f);
        }
    }

    const int cur = FindSpot(Views::Current());

    int inGroup = 0;
    for (int i = 0; i < kSpotCount; ++i) {
        if (kSpots[i].group == s.group) ++inGroup;
    }

    constexpr float kColW = 190.0f;
    const float listLeft = pl + 213.0f - kColW - 3.0f;
    const float listY = pt + 156.0f;

    int hoverSpot = -1;
    if (live) {
        int k = 0;
        for (int i = 0; i < kSpotCount; ++i) {
            if (kSpots[i].group != s.group) continue;
            const float bx = listLeft + static_cast<float>(k % 2) * (kColW + 6.0f);
            const float by = listY + static_cast<float>(k / 2) * 15.0f;
            if (inside(bx, by, kColW, 13.0f)) hoverSpot = i;
            ++k;
        }
    }

    for (int i = 0; i < kSpotCount; ++i) {
        const Spot& sp = kSpots[i];
        const bool mine = sp.group == s.group;
        const float px = X(sp.eye.x);
        const float py = Y(sp.eye.z);
        ui.AddRect(UiRect{px - 1.0f, py - 1.0f, 3.0f, 3.0f}, tint(white, mine ? 1.0f : 0.35f, midFade));
        if (mine) {
            float dx = sp.target.x - sp.eye.x;
            float dz = sp.target.z - sp.eye.z;
            const float len = std::sqrt(dx * dx + dz * dz);
            if (len > 0.001f) {
                dx /= len;
                dz /= len;
                for (int step = 3; step <= 6; ++step) {
                    ui.AddRect(UiRect{std::floor(px + dx * static_cast<float>(step)),
                                      std::floor(py - dz * static_cast<float>(step)), 1.0f, 1.0f},
                               tint(white, 0.85f, midFade));
                }
            }
        }
        if (i == target) ui.AddRectOutline(UiRect{px - 5.0f, py - 5.0f, 11.0f, 11.0f}, tint(goldLine, 0.45f + 0.55f * gpulse, midFade), 1.0f);
        if (i == hoverSpot) ui.AddRectOutline(UiRect{px - 4.0f, py - 4.0f, 9.0f, 9.0f}, tint(white, 1.0f, midFade), 1.0f);
        if (i == cur) {
            const float pulse = 0.5f + 0.5f * std::sin(s.time * 5.0f);
            ui.AddRectOutline(UiRect{px - 4.0f, py - 4.0f, 9.0f, 9.0f}, tint(violet, 0.5f + 0.5f * pulse, midFade), 1.0f);
        }
    }

    const std::string header = std::string(kGroups[s.group]) + "   " + std::to_string(inGroup) +
                               (inGroup == 1 ? " POINT" : " POINTS");
    ui.AddText(pl + 14.0f, pt + 143.0f + botOff, header, tint(ice, 1.0f, bot));
    if (cur >= 0) {
        const std::string here = std::string("YOU ARE HERE: ") + kSpots[cur].label;
        ui.AddText(pl + 411.0f - static_cast<float>(strace::MeasureTextWidth(here)), pt + 143.0f + botOff, here,
                   tint(violet, 1.0f, bot));
    }

    int k = 0;
    for (int i = 0; i < kSpotCount; ++i) {
        const Spot& sp = kSpots[i];
        if (sp.group != s.group) continue;
        const float bx = listLeft + static_cast<float>(k % 2) * (kColW + 6.0f);
        const float by = listY + static_cast<float>(k / 2) * 15.0f + botOff;
        ++k;
        const bool hovered = i == hoverSpot;
        UiColor frame = i == cur ? violet : UiColor{0.7f, 0.74f, 0.8f, 1.0f};
        if (i == target) {
            frame = UiColor{1.0f, 0.74f + 0.1f * gpulse, 0.2f + 0.2f * gpulse, 1.0f};
            ui.AddRectOutline(UiRect{bx - 2.0f, by - 2.0f, kColW + 4.0f, 17.0f}, tint(goldLine, 0.3f + 0.7f * gpulse, bot), 1.0f);
        }
        if (hovered) {
            ui.AddRect(UiRect{bx, by, kColW, 13.0f}, tint(frame, 1.0f, bot));
        } else {
            ui.AddRectOutline(UiRect{bx, by, kColW, 13.0f}, tint(frame, 1.0f, bot), 1.0f);
        }
        const std::string label = sp.label;
        const float tw = static_cast<float>(strace::MeasureTextWidth(label));
        ui.AddText(std::floor(bx + (kColW - tw) * 0.5f), by + 3.0f, label, tint(hovered ? ink : frame, 1.0f, bot));
    }

    const std::string footer = "CLICK A ROOM  /  CLICK A POINT TO TRAVEL";
    ui.AddText(std::floor(pl + 213.0f - static_cast<float>(strace::MeasureTextWidth(footer)) * 0.5f),
               pt + 222.0f + botOff, footer, tint(iceDim, 1.0f, bot));

    const int hoverKey = hoverSpot >= 0 ? hoverSpot : (hoverGroup >= 0 ? 100 + hoverGroup : -1);
    if (live && hoverKey != s.lastHover && hoverKey >= 0) Sfx::Play("menu_hover");
    s.lastHover = live ? hoverKey : -1;

    if (live && input.Pressed("pointer_click")) {
        if (hoverSpot >= 0) {
            const std::string id = kSpots[hoverSpot].id;
            Hide();
            if (id != Views::Current()) view_travel::Go(id);
        } else if (hoverGroup >= 0 && hoverGroup != s.group) {
            s.group = hoverGroup;
            Sfx::Play("menu_click", -2.0f);
        }
    }
}

}
#pragma once
// All images are imported using PowerShell; the engine does not yet support PNG for canvas, UI, or code, so it must be imported raw lol
#include "../Data/TitleBitmap2.h"
#include "../Services/Sfx.h"

#include "Engine/Input/InputService.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiDrawList.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace anomaly {

class Facility2Menu {
public:
    int Draw(strace::UiDrawList& ui, int w, int h, float appear, float fade, bool interactive, float dt) {
        if (appear <= 0.0f) {
            Reset();
            return -1;
        }
        m_time += dt;
        m_flow += dt * (fade < 1.0f ? 5.0f : 1.0f);
        m_notice = std::max(m_notice - dt, 0.0f);

        const int bob = static_cast<int>(std::lround(std::sin(m_time * 6.2831853f / 4.5f)));
        const int left = w / 2 - title2::kWidth / 2;
        const int top = static_cast<int>(h * 0.3f) - title2::kHeight / 2 + bob;

        DrawBeam(ui, static_cast<float>(left) + kBeamX, static_cast<float>(top) + kBeamY,
                 Sat((appear - 1.1f) / 0.6f), fade);
        DrawLogo(ui, left, top, Sat((appear - 0.3f) / 1.0f) * fade);

        const std::string sub = "PARTICLE ACCELERATOR";
        ui.AddText(static_cast<float>(w / 2 - strace::MeasureTextWidth(sub) / 2),
                   static_cast<float>(top - bob + title2::kHeight / 2 + 28), sub,
                   Ice().WithAlpha(Sat((appear - 1.1f) / 0.4f) * fade));

        if (m_notice > 0.0f) {
            const std::string text = "NO ACCESS - CHAMBER UNDER CONSTRUCTION";
            ui.AddText(static_cast<float>(w / 2 - strace::MeasureTextWidth(text) / 2),
                       static_cast<float>(static_cast<int>(h * 0.88f)), text,
                       strace::UiColor{1.0f, 0.35f, 0.3f, Sat(m_notice * 3.0f) * fade});
        }

        return DrawButtons(ui, w, h, appear, fade, interactive, dt);
    }

private:
    static constexpr int kCount = 4;

    static constexpr float kBeamX = 93.0f;
    static constexpr float kBeamY = 22.0f;
    static constexpr float kDirX = 0.769f;
    static constexpr float kDirY = -0.639f;
    static constexpr float kInLogo = 32.0f;
    static constexpr float kReach = 340.0f;

    static float Sat(float v) { return std::clamp(v, 0.0f, 1.0f); }
    static strace::UiColor Ice() { return strace::UiColor{0.35f, 0.75f, 1.0f, 1.0f}; }
    static strace::UiColor White() { return strace::UiColor{0.96f, 0.97f, 1.0f, 1.0f}; }

    void Reset() {
        m_time = 0.0f;
        m_flow = 0.0f;
        m_notice = 0.0f;
        m_picked = -1;
        for (int i = 0; i < kCount; ++i) {
            m_hoverT[i] = 0.0f;
            m_hovered[i] = false;
        }
    }

    void DrawBeam(strace::UiDrawList& ui, float cx, float cy, float grow, float fade) const {
        if (grow <= 0.0f) return;
        const float reach = kInLogo + (kReach - kInLogo) * grow;
        for (float side : {-1.0f, 1.0f}) {
            ui.AddLine(cx + kDirX * kInLogo * side, cy + kDirY * kInLogo * side, cx + kDirX * reach * side,
                       cy + kDirY * reach * side, Ice().WithAlpha(0.18f * fade));
        }
        constexpr int kParticles = 14;
        for (int i = 0; i < kParticles; ++i) {
            const float u = std::fmod(m_flow * 0.22f + static_cast<float>(i) / kParticles, 1.0f);
            const float s = u * 2.0f * kReach - kReach;
            if (std::fabs(s) < kInLogo || std::fabs(s) > reach) continue;
            const float x = cx + kDirX * s;
            const float y = cy + kDirY * s;
            ui.AddLine(x, y, x - kDirX * 9.0f, y - kDirY * 9.0f, Ice().WithAlpha(0.8f * fade),
                       i % 3 == 0 ? 2.0f : 1.0f);
        }
    }

    static void DrawLogo(strace::UiDrawList& ui, int left, int top, float progress) {
        if (progress <= 0.0f) return;
        static const int kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
        constexpr float kEdge = 0.12f;
        const float p = progress * (1.0f + kEdge);
        for (const title2::Run& run : title2::kRuns) {
            const title2::Color& c = title2::kPalette[run.color];
            const strace::UiColor color{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f};
            const int y = top + run.y;
            if (progress >= 1.0f) {
                ui.AddRect(strace::UiRect{static_cast<float>(left + run.x), static_cast<float>(y),
                                          static_cast<float>(run.n), 1.0f},
                           color);
                continue;
            }
            for (int i = 0; i < run.n; ++i) {
                const int x = left + run.x + i;
                const float noise = std::sin(x * 12.9898f + y * 78.233f) * 43758.5453f;
                const float bayer = (kBayer[(x & 3) + (y & 3) * 4] + 0.5f) / 16.0f;
                const float th = bayer + (noise - std::floor(noise) - bayer) * 0.35f;
                if (th > p) continue;
                ui.AddRect(strace::UiRect{static_cast<float>(x), static_cast<float>(y), 1.0f, 1.0f},
                           th > p - kEdge ? Ice().WithAlpha(color.a) : color);
            }
        }
    }

    int DrawButtons(strace::UiDrawList& ui, int w, int h, float appear, float fade, bool interactive, float dt) {
        static const char* const kLabels[kCount] = {"ENTER THE CHAMBER", "SETTINGS", "ENDINGS", "FACILITIES"};
        const float mx = strace::InputService::Actions().CursorX();
        const float my = strace::InputService::Actions().CursorY();
        int picked = -1;
        float y = static_cast<float>(static_cast<int>(h * 0.7f) - 28);

        for (int i = 0; i < kCount; ++i, y += 15.0f) {
            const std::string text = kLabels[i];
            const int textW = strace::MeasureTextWidth(text);
            const float x = static_cast<float>(w / 2 - textW / 2);

            const bool over = interactive && mx >= x - 14.0f && mx < x + textW + 14.0f && my >= y - 3.0f &&
                              my < y + 12.0f;
            if (over && !m_hovered[i]) Sfx::Play("menu_hover");
            m_hovered[i] = over;
            m_hoverT[i] = Sat(m_hoverT[i] + (over ? dt : -dt) * 5.0f);

            if (over && strace::InputService::Actions().Pressed("pointer_click")) {
                if (i == 0) {
                    Sfx::Play("crt_power_off", -8.0f, 1.8f);
                    m_notice = 1.8f;
                } else {
                    Sfx::Play("menu_click");
                    picked = i;
                    m_picked = i;
                }
            }

            const float alpha = Sat((appear - (1.0f + 0.15f * i)) / 0.35f) * fade;
            if (alpha <= 0.0f) continue;

            strace::UiColor color{0.6f, 0.66f, 0.74f, alpha};
            if (i == 0) color = strace::UiColor{0.3f, 0.33f, 0.38f, alpha};
            else if (m_picked == i) color = Ice().WithAlpha(alpha);
            else if (over) color = White().WithAlpha(alpha);
            ui.AddText(x, y, text, color);

            const float e = m_hoverT[i];
            if (e <= 0.0f) continue;
            const float end = x + std::floor(textW * e);
            ui.AddRect(strace::UiRect{x, y + 9.0f, end - x, 1.0f}, Ice().WithAlpha(e * alpha));
            ui.AddLine(end - 2.0f, y + 11.0f, end + 2.0f, y + 7.0f, White().WithAlpha(e * alpha), 2.0f);
        }
        return picked;
    }

    float m_time = 0.0f;
    float m_flow = 0.0f;
    float m_notice = 0.0f;
    int m_picked = -1;
    float m_hoverT[kCount] = {};
    bool m_hovered[kCount] = {};
};

} // namespace anomaly
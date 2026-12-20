#pragma once

#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiDrawList.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace anomaly::chip {

inline constexpr float kHeight = 13.0f;

inline float Width(const std::string& text) { return static_cast<float>(strace::MeasureTextWidth(text, 1)) + 16.0f; }

inline void Corners(strace::UiDrawList& ui, float x, float y, float w, float h, const strace::UiColor& c) {
    const float len = 3.0f;
    ui.AddRect(strace::UiRect{x, y, len, 1.0f}, c);
    ui.AddRect(strace::UiRect{x, y, 1.0f, len}, c);
    ui.AddRect(strace::UiRect{x + w - len, y + h - 1.0f, len, 1.0f}, c);
    ui.AddRect(strace::UiRect{x + w - 1.0f, y + h - len, 1.0f, len}, c);
}

inline void Draw(strace::UiDrawList& ui, float x, float y, const std::string& text, const strace::UiColor& color,
                 float alpha) {
    if (alpha <= 0.0f || text.empty()) return;
    const float w = Width(text);
    ui.AddRect(strace::UiRect{x, y, w, kHeight}, strace::UiColor{0.02f, 0.03f, 0.05f, 0.5f * alpha});
    Corners(ui, x, y, w, kHeight, strace::UiColor{color.r, color.g, color.b, 0.75f * alpha});
    ui.AddRect(strace::UiRect{x + 5.0f, y + 5.0f, 3.0f, 3.0f}, strace::UiColor{color.r, color.g, color.b, alpha});
    ui.AddText(x + 11.0f, y + 3.0f, text, strace::UiColor{color.r, color.g, color.b, 0.9f * alpha}, 1);
}

inline void DrawRight(strace::UiDrawList& ui, float right, float y, const std::string& text,
                      const strace::UiColor& color, float alpha) {
    Draw(ui, std::floor(right - Width(text)), y, text, color, alpha);
}

inline void DrawCenter(strace::UiDrawList& ui, float width, float y, const std::string& text,
                       const strace::UiColor& color, float alpha) {
    Draw(ui, std::floor((width - Width(text)) * 0.5f), y, text, color, alpha);
}

}

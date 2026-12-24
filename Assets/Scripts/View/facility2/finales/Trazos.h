#pragma once

#include "Engine/UI/UiDrawList.h"

#include <string>

namespace anomaly::trazos
{

inline const strace::UiColor kIce{0.66f, 0.88f, 1.0f, 1.0f};
inline const strace::UiColor kBone{0.95f, 0.94f, 0.90f, 1.0f};
inline const strace::UiColor kEmber{1.0f, 0.38f, 0.16f, 1.0f};
inline const strace::UiColor kGold{1.0f, 0.80f, 0.40f, 1.0f};
inline const strace::UiColor kMint{0.52f, 1.0f, 0.74f, 1.0f};
inline const strace::UiColor kAsh{0.46f, 0.50f, 0.56f, 1.0f};

strace::UiColor Fade(const strace::UiColor& color, float alpha);
strace::UiColor Mix(const strace::UiColor& from, const strace::UiColor& to, float amount);

void Arc(strace::UiDrawList& ui, float x, float y, float radius, float from, float to, const strace::UiColor& color,
         float thickness = 1.0f);
void Dots(strace::UiDrawList& ui, float x, float y, float radius, int count, float lit, const strace::UiColor& on,
          const strace::UiColor& off);
void Bracket(strace::UiDrawList& ui, float x, float y, float half, float arm, const strace::UiColor& color);
void Leader(strace::UiDrawList& ui, float x, float y, float toX, float toY, const strace::UiColor& color);
void Text(strace::UiDrawList& ui, float x, float y, const std::string& text, const strace::UiColor& color, int scale = 1);
void TextCenter(strace::UiDrawList& ui, float x, float y, const std::string& text, const strace::UiColor& color,
                int scale = 1);
void TextRight(strace::UiDrawList& ui, float right, float y, const std::string& text, const strace::UiColor& color,
               int scale = 1);
std::string Typed(const std::string& text, float seconds, float lettersPerSecond = 32.0f);
std::string Scrambled(const std::string& text, float amount, float time);
void Wave(strace::UiDrawList& ui, float x, float y, float width, float height, float phase, float turns,
          const strace::UiColor& color);
void Shade(strace::UiDrawList& ui, float x, float y, float width, float height, float strength);
void Mist(strace::UiDrawList& ui, float depth, float time, float strength);
void Vignette(strace::UiDrawList& ui, float strength);
void Bars(strace::UiDrawList& ui, float amount, float top = 22.0f, float bottom = 22.0f);

}

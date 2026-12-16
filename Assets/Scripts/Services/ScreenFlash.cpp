#include "ScreenFlash.h"

#include "Engine/Gameplay/GameTime.h"

#include <algorithm>

using namespace strace;

namespace anomaly {

namespace {

struct State {
    DirectX::XMFLOAT3 rgb{1.0f, 1.0f, 1.0f};
    float alpha = 0.0f;
    // Cada fundido nuevo deja sin efecto al anterior. Con tweens sueltos dos
    // fundidos encimados pelearian por el mismo alfa - el micro-destello de un
    // golpe cayendo encima del velo de la explosion - y ganaria el que termine
    // ultimo, que no es el que se pidio ultimo.
    int generation = 0;
};

State& Get() {
    static State s;
    return s;
}

} // namespace

void ScreenFlash::Set(const DirectX::XMFLOAT3& rgb, float alpha) {
    State& s = Get();
    ++s.generation;
    s.rgb = rgb;
    s.alpha = std::clamp(alpha, 0.0f, 1.0f);
}

Co ScreenFlash::To(DirectX::XMFLOAT3 rgb, float alpha, float seconds) {
    State& s = Get();
    const int gen = ++s.generation;
    const DirectX::XMFLOAT3 from = s.rgb;
    const float fromA = s.alpha;
    for (float t = 0.0f; t < seconds; t += GameTime::Delta()) {
        if (s.generation != gen) co_return;
        const float k = t / seconds;
        s.rgb = {from.x + (rgb.x - from.x) * k, from.y + (rgb.y - from.y) * k, from.z + (rgb.z - from.z) * k};
        s.alpha = fromA + (alpha - fromA) * k;
        co_await NextFrame();
    }
    if (s.generation != gen) co_return;
    s.rgb = rgb;
    s.alpha = alpha;
}

Co ScreenFlash::AlphaTo(float alpha, float seconds) { co_await To(Get().rgb, alpha, seconds); }

float ScreenFlash::Alpha() { return Get().alpha; }

void ScreenFlash::Clear() {
    State& s = Get();
    ++s.generation;
    s.alpha = 0.0f;
}

void ScreenFlash::Draw(UiDrawList& ui, float width, float height) {
    const State& s = Get();
    if (s.alpha <= 0.001f) return;
    ui.AddRect(UiRect{0.0f, 0.0f, width, height}, UiColor::Rgba(s.rgb.x, s.rgb.y, s.rgb.z, s.alpha));
}

} // namespace anomaly

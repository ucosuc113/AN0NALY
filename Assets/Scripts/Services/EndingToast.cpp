#include "EndingToast.h"
#include "SafeArea.h"

#include "../Core/Endings.h"
#include "GameWorld.h"

#include "Engine/UI/PixelFont.h"

#include <algorithm>
#include <cmath>
#include <deque>

using namespace strace;

namespace anomaly {

namespace {

struct Text
{
    std::string title;
    std::string counter;
};
struct State {
    std::deque<std::string> queue;
    std::deque<Text> texts;
    bool showing = false;
    float t = 0.0f;
    std::string title;
    std::string counter;
};

State& Get() {
    static State s;
    return s;
}

// Tiempos del original: 0,45 entra, 0,03 por letra, 4,5 de espera, 0,35 sale.
constexpr float kIn = 0.45f;
constexpr float kPerChar = 0.03f;
constexpr float kHold = 4.5f;
constexpr float kOut = 0.35f;

float Slide(const State& s) {
    const float typed = kPerChar * static_cast<float>(s.title.size());
    if (s.t < kIn) {
        // TRANS_BACK / EASE_OUT: pasa un poco de largo y vuelve.
        const float x = s.t / kIn - 1.0f;
        constexpr float c1 = 1.70158f;
        return 1.0f + (c1 + 1.0f) * x * x * x + c1 * x * x;
    }
    const float outStart = kIn + typed + kHold;
    if (s.t < outStart) return 1.0f;
    const float x = std::min((s.t - outStart) / kOut, 1.0f);
    return 1.0f - x * x;
}

}

void EndingToast::Push(const std::string& endingId) { Get().queue.push_back(endingId); }

void EndingToast::PushText(const std::string& title, int seen, int total)
{
    Get().texts.push_back({title, std::to_string(seen) + "/" + std::to_string(total)});
}

void EndingToast::Reset() { Get() = State{}; }

void EndingToast::Draw(UiDrawList& ui, float width, float dt) {
    State& s = Get();
    if (!s.showing) {
        if (!s.texts.empty())
        {
            s.title = s.texts.front().title;
            s.counter = s.texts.front().counter;
            s.texts.pop_front();
        }
        else
        {
            if (s.queue.empty())
            {
                return;
            }

            const std::string id = s.queue.front();
            s.queue.pop_front();
            const EndingInfo* info = Endings::Find(id);
            s.title = info ? info->title : id;
            const Endings& ledger = GameWorld::EndingsLedger();
            s.counter = std::to_string(ledger.Count()) + "/" + std::to_string(Endings::kCount);
        }
        s.showing = true;
        s.t = 0.0f;
    }
    s.t += dt;
    const float typed = kPerChar * static_cast<float>(s.title.size());
    if (s.t >= kIn + typed + kHold + kOut) {
        s.showing = false;
        return;
    }
    const float slide = Slide(s);
    if (slide <= 0.0f) return;

    const int w = std::max(MeasureTextWidth(s.title) + 16, 110);
    constexpr int kH = 26;
    constexpr int kMarginRight = 6;
    constexpr int kMarginTop = 20;
    const SafeArea safe = SafeArea::Get();
    (void)width; // el ancho de la imagen no es el de lo que se ve
    const int x = static_cast<int>(safe.right) - kMarginRight - static_cast<int>(std::lround(w * slide));
    const int y = static_cast<int>(safe.top) + kMarginTop;
    const UiColor fill{0.012f, 0.012f, 0.016f, 0.88f};
    const UiColor frame{0.3f, 0.3f, 0.33f, 1.0f};
    const UiColor accent{1.0f, 0.52f, 0.14f, 1.0f};
    const UiColor title{0.96f, 0.95f, 0.92f, 1.0f};
    const UiColor dim{0.5f, 0.5f, 0.55f, 1.0f};

    ui.AddRect(UiRect{(float)x, (float)y, (float)w, (float)kH}, fill);
    ui.AddRect(UiRect{(float)x, (float)y, (float)w, 1.0f}, frame);
    ui.AddRect(UiRect{(float)x, (float)(y + kH - 1), (float)w, 1.0f}, frame);
    ui.AddRect(UiRect{(float)x, (float)y, 1.0f, (float)kH}, frame);
    ui.AddRect(UiRect{(float)(x + w - 1), (float)y, 1.0f, (float)kH}, frame);
    const float pulse = 0.7f + 0.3f * std::sin(s.t * 6.0f);
    ui.AddRect(UiRect{(float)x, (float)y, 3.0f, (float)kH}, accent.WithAlpha(pulse));
    ui.AddText((float)(x + 7), (float)(y + 4), "ENDING UNLOCKED", accent);
    ui.AddText((float)(x + w - 6 - MeasureTextWidth(s.counter)), (float)(y + 4), s.counter, dim);
    const int chars = std::clamp(static_cast<int>((s.t - kIn) / kPerChar) + 1, 0, static_cast<int>(s.title.size()));
    ui.AddText((float)(x + 7), (float)(y + 15), s.title.substr(0, static_cast<size_t>(chars)), title);
}

} // namespace anomaly

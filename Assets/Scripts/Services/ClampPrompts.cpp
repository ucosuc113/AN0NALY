#include "ClampPrompts.h"

#include "GameCamera.h"
#include "MeshPoints.h"
#include "Pointer.h"
#include "Sfx.h"
#include "Views.h"

#include "Engine/Input/InputService.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiDrawList.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace strace;

namespace anomaly {

namespace {

// Los @export del original.
constexpr int kBoxOpen = 21;
constexpr int kBoxShut = 9;
constexpr int kHitSize = 29;
constexpr int kTeachCount = 3;
const DirectX::XMFLOAT3 kFrame{1.0f, 0.52f, 0.14f};
const DirectX::XMFLOAT3 kUrgent{1.0f, 0.25f, 0.2f};
const DirectX::XMFLOAT3 kHover{0.96f, 0.95f, 0.92f};
const DirectX::XMFLOAT3 kSaved{0.45f, 1.0f, 0.75f};
constexpr int kGlyphH = 7;

struct Prompt {
    int id = 0;
    const GameObject* target = nullptr;
    // El centro de las mallas, en el espacio de la pieza: el origen de un FBX
    // puede estar lejos de lo que se ve, y el cerco tiene que caer encima.
    DirectX::XMFLOAT3 center{};
    float window = 2.5f;
    float left = 2.5f;
    DirectX::XMFLOAT3 tint{};
    bool teach = false;
    bool onScreen = false;
    bool done = false;
    bool saved = false;
    bool hover = false;
    float fade = 1.0f;
    float time = 0.0f;
    float x = 0.0f, y = 0.0f; // centro en pixeles de la UI
};

struct State {
    std::vector<Prompt> live;
    // Los resueltos, para que quien espera pueda leer el resultado aunque el
    // cerco ya se haya ido de la pantalla.
    std::vector<std::pair<int, bool>> results;
    int nextId = 1;
    int shown = 0;
    bool calm = false;
};

State& Get() {
    static State s;
    return s;
}

DirectX::XMFLOAT3 Lerp3(const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b, float k) {
    return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k};
}

bool Interactive() { return !Views::Cinematic(); }

void Finish(Prompt& p, bool saved) {
    if (p.done) return;
    p.done = true;
    p.saved = saved;
    p.hover = false;
    Get().results.push_back({p.id, saved});
}

// `ease(k, 2.0)` de Godot: una curva que arranca lenta (k^2).
float EaseIn2(float k) { return k * k; }

} // namespace

int ClampPrompts::Open(const GameObject* target, float window, const DirectX::XMFLOAT3& tint) {
    State& s = Get();
    Prompt p;
    p.id = s.nextId++;
    p.target = target;
    p.window = std::max(window, 0.3f);
    p.left = p.window;
    p.tint = Lerp3(tint, {1.0f, 1.0f, 1.0f}, 0.25f);
    p.teach = s.shown < kTeachCount;
    ++s.shown;
    if (target) {
        DirectX::XMFLOAT3 c{};
        if (!SubtreeCenterWorld(*target, c)) c = ComputeWorldPosition(*target);
        const DirectX::XMMATRIX inv = DirectX::XMMatrixInverse(nullptr, ComputeWorldMatrix(*target));
        DirectX::XMStoreFloat3(&p.center, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&c), inv));
    }
    s.live.push_back(p);
    Sfx::Play("crt_hover", -8.0f, 1.2f);
    return p.id;
}

bool ClampPrompts::Resolved(int id) {
    for (const auto& r : Get().results) {
        if (r.first == id) return true;
    }
    return false;
}

bool ClampPrompts::Saved(int id) {
    for (const auto& r : Get().results) {
        if (r.first == id) return r.second;
    }
    return false;
}

int ClampPrompts::OffscreenCount() {
    int n = 0;
    for (const Prompt& p : Get().live) {
        if (!p.done && !p.onScreen) ++n;
    }
    return n;
}

int ClampPrompts::LiveCount() {
    int n = 0;
    for (const Prompt& p : Get().live) n += p.done ? 0 : 1;
    return n;
}

void ClampPrompts::Clear() {
    for (Prompt& p : Get().live) Finish(p, false);
}

void ClampPrompts::SetCalm(bool calm) { Get().calm = calm; }

void ClampPrompts::ResolveForTest(int id, bool saved) {
    for (Prompt& p : Get().live) {
        if (p.id == id) Finish(p, saved);
    }
}

int ClampPrompts::LastOpened() { return Get().nextId - 1; }

void ClampPrompts::Reset() {
    State& s = Get();
    s.live.clear();
    s.results.clear();
    s.shown = 0;
}

void ClampPrompts::Update(float dt) {
    State& s = Get();
    if (s.live.empty()) return;
    GameView view;
    const bool haveView = CurrentGameView(view);
    const InputActions& input = InputService::Actions();
    const float cx = input.CursorX();
    const float cy = input.CursorY();
    bool blocked = false;

    for (Prompt& p : s.live) {
        p.time += dt;
        if (p.done) {
            // Destello de cierre y adios.
            p.fade = std::max(p.fade - dt * 4.0f, 0.0f);
            continue;
        }
        p.left -= dt;

        // Sigue a la pieza en pantalla; se apaga si no se ve.
        p.onScreen = false;
        if (haveView && p.target && p.target->active && Interactive()) {
            DirectX::XMFLOAT3 world{};
            DirectX::XMStoreFloat3(&world, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&p.center),
                                                                            ComputeWorldMatrix(*p.target)));
            float x = 0.0f, y = 0.0f;
            const float half = kHitSize * 0.5f;
            if (ProjectToUi(view, world, x, y) && x >= half && y >= half && x <= view.width - half &&
                y <= view.height - half) {
                p.x = std::round(x);
                p.y = std::round(y);
                p.onScreen = true;
            }
        }

        const bool over = p.onScreen && input.CursorInside() && std::fabs(cx - p.x) <= kHitSize * 0.5f &&
                          std::fabs(cy - p.y) <= kHitSize * 0.5f;
        if (over && !p.hover) Sfx::Play("menu_hover", -4.0f);
        p.hover = over;
        if (over) {
            blocked = true;
            if (input.Pressed("pointer_click")) {
                Finish(p, true);
                continue;
            }
        }
        if (p.left <= 0.0f) Finish(p, false);
    }
    if (blocked) Pointer::BlockThisFrame();

    s.live.erase(std::remove_if(s.live.begin(), s.live.end(),
                                [](const Prompt& p) { return p.done && p.fade <= 0.0f; }),
                 s.live.end());
}

// El cerco: cuatro escuadras que se cierran sobre la pieza mientras queda
// tiempo, y una barra fina debajo con lo que falta.
void ClampPrompts::Draw(UiDrawList& ui) {
    const State& s = Get();
    for (const Prompt& p : s.live) {
        if (!p.onScreen && !p.done) continue;
        if (p.done && !p.onScreen) continue;
        const float k = 1.0f - std::clamp(p.left / p.window, 0.0f, 1.0f);
        int side = static_cast<int>(std::lround(kBoxOpen + (kBoxShut - kBoxOpen) * k));
        if (p.done) {
            // Al salvarla se cierra de golpe; si se la llevan, se abre y se va.
            side = p.saved ? kBoxShut
                           : static_cast<int>(std::lround(kBoxOpen + 8.0f * (1.0f - p.fade)));
        }
        const int cxp = static_cast<int>(p.x);
        const int cyp = static_cast<int>(p.y);
        const int rx = cxp - side / 2, ry = cyp - side / 2;

        const float urgency = EaseIn2(k);
        DirectX::XMFLOAT3 col = Lerp3(Lerp3(kFrame, p.tint, 0.25f), kUrgent, urgency);
        if (p.hover) col = kHover;
        if (p.done) col = p.saved ? kSaved : kUrgent;
        // Late mas rapido cuanto menos queda (con REDUCE FLASHING, apenas).
        const float period = 0.5f + (0.16f - 0.5f) * urgency;
        const float dim = s.calm ? 0.75f : 0.35f;
        const bool on = p.done || std::fmod(p.time, period) < period * 0.62f;
        if (!on) col = {col.x * (1.0f - dim), col.y * (1.0f - dim), col.z * (1.0f - dim)};
        const UiColor c = UiColor::Rgba(col.x, col.y, col.z, p.fade);

        // Escuadras: brazos de 5 px.
        constexpr int arm = 5;
        const int corners[4][2] = {{rx, ry}, {rx + side - 1, ry}, {rx, ry + side - 1}, {rx + side - 1, ry + side - 1}};
        for (const auto& corner : corners) {
            const int sx = corner[0] == rx ? 1 : -1;
            const int sy = corner[1] == ry ? 1 : -1;
            ui.AddRect(UiRect{static_cast<float>(std::min(corner[0], corner[0] + sx * (arm - 1))),
                              static_cast<float>(corner[1]), static_cast<float>(arm), 1.0f},
                       c);
            ui.AddRect(UiRect{static_cast<float>(corner[0]),
                              static_cast<float>(std::min(corner[1], corner[1] + sy * (arm - 1))), 1.0f,
                              static_cast<float>(arm)},
                       c);
        }
        // El punto de agarre.
        if (!p.done || p.saved) ui.AddRect(UiRect{static_cast<float>(cxp), static_cast<float>(cyp), 1.0f, 1.0f}, c);
        if (p.done) continue;

        // La barra de tiempo, pegada abajo del cerco.
        const int by = ry + side + 2;
        const int bx = cxp - side / 2;
        ui.AddRect(UiRect{static_cast<float>(bx), static_cast<float>(by), static_cast<float>(side), 1.0f},
                   UiColor::Rgba(col.x, col.y, col.z, 0.25f));
        const float fill = std::round(side * std::clamp(p.left / p.window, 0.0f, 1.0f));
        ui.AddRect(UiRect{static_cast<float>(bx), static_cast<float>(by), fill, 1.0f}, c);
        if (p.hover || p.teach) {
            const char* label = "CLAMP";
            const int tw = MeasureTextWidth(label);
            ui.AddText(static_cast<float>(cxp - tw / 2), static_cast<float>(ry - kGlyphH - 2), label, c);
        }
    }
}

} // namespace anomaly

#include "Pantallas.h"
#include "FocusNav.h"

#include "../../Services/GameFlow.h"
#include "../../Services/MeshPoints.h"
#include "../../Services/Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/Screens.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/SceneTransform.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

using namespace strace;
namespace dx = DirectX;
using namespace anomaly;

namespace {

constexpr float kPixelsPerMeter = 250.0f;
constexpr float kBootSeconds = 1.6f;
constexpr float kSettleSeconds = 1.2f;
constexpr float kLookDelay = 0.9f;
constexpr float kShot = 1.2f;
constexpr float kPullBack = 0.08f;
const wchar_t* const kScreenMaterial = L"Assets/Materials/Screen.strmat";
const char* const kShots[] = {"Monitor3", "Pantalla_Iny2", "Monitor_Refri2"};

struct Fixed {
    const char* name;
    int width;
    int height;
};

constexpr Fixed kFixed[] = {{"Monitor3", 180, 50}, {"Pantalla_Imanes", 180, 80}};

struct Pane {
    GameObject* node = nullptr;
    ScreenId id = kNoScreen;
    int submesh = -1;
    int width = 0;
    int height = 0;
    float delay = 0.0f;
    bool claimed = false;
    bool shown = false;
    std::string label;
};

enum class State { Off, Boot, Signal };

std::vector<Pane> g_panes;
State g_state = State::Off;
float g_clock = 0.0f;
float g_time = 0.0f;
bool g_cinematicDone = false;
int g_cinematic = 0;
int g_shot = -1;
std::vector<std::string> g_shots;
float g_cinematicClock = 0.0f;
std::string g_origin;

std::string Label(const std::string& name) {
    std::string out = name;
    if (out.rfind("Pantalla_", 0) == 0) out = out.substr(9);
    for (char& c : out) {
        if (c == '_') c = ' ';
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return out;
}

std::uint32_t Hash(std::uint32_t v) {
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    v ^= v >> 16;
    return v;
}

int Frame15() { return static_cast<int>(g_clock * 15.0f); }

float BootEnd() {
    float end = 0.0f;
    for (const Pane& p : g_panes) end = std::max(end, p.delay);
    return end + kBootSeconds + kSettleSeconds;
}

float DelayFor(const std::string& name, int (&count)[4]) {
    int group = 3;
    if (name.rfind("Monitor_Refri", 0) == 0 || name.rfind("Pantalla_Bomba", 0) == 0) {
        group = 2;
    } else if (name.rfind("Monitor", 0) == 0) {
        group = 0;
    } else if (name.rfind("Pantalla_Iny", 0) == 0) {
        group = 1;
    }
    static const float kBase[4] = {0.0f, 0.4f, 1.1f, 0.5f};
    static const float kStep[4] = {0.1f, 0.1f, 0.1f, 0.1f};
    return kLookDelay + kBase[group] + kStep[group] * static_cast<float>(count[group]++);
}
void PaintBoot(UiDrawList& ui, const Pane& p, float local) {
    const UiColor head{0.45f, 0.85f, 1.0f, 1.0f};
    const UiColor dim{0.62f, 0.7f, 0.78f, 1.0f};
    const UiColor ok{0.45f, 1.0f, 0.55f, 1.0f};
    const float progress = std::clamp(local / kBootSeconds, 0.0f, 1.0f);
    const int w = p.width;
    const int h = p.height;
    ui.AddText(4.0f, 3.0f, "ANOMALY  MAP 1", head, 1);
    ui.AddText(4.0f, 12.0f, p.label, dim, 1);
    if (h < 40) return;
    char buf[48];
    const int dots = 1 + (static_cast<int>(local * 4.0f) % 3);
    std::string link = "LINKING";
    link.append(static_cast<size_t>(dots), '.');
    const float barY = static_cast<float>(h) - 12.0f;
    if (progress < 1.0f) {
        ui.AddText(4.0f, barY - 10.0f, link, dim, 1);
    } else {
        ui.AddText(4.0f, barY - 10.0f, "LINK OK", ok, 1);
    }
    ui.AddRectOutline(UiRect{4.0f, barY, static_cast<float>(w - 8), 6.0f}, UiColor{0.35f, 0.5f, 0.62f, 1.0f}, 1.0f);
    ui.AddRect(UiRect{5.0f, barY + 1.0f, static_cast<float>(w - 10) * progress, 4.0f}, progress < 1.0f ? head : ok);
    std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(progress * 100.0f));
    const int tw = MeasureTextWidth(buf, 1);
    ui.AddText(static_cast<float>(w - 4 - tw), barY - 10.0f, buf, progress < 1.0f ? dim : ok, 1);
}

void PaintNoSignal(UiDrawList& ui, const Pane& p, float local) {
    const int w = p.width;
    const int h = p.height;
    const std::uint32_t frame = static_cast<std::uint32_t>(Frame15());
    const int cell = 6;
    for (int cy = 0; cy < h; cy += cell) {
        for (int cx = 0; cx < w; cx += cell) {
            const std::uint32_t r = Hash(static_cast<std::uint32_t>(cx * 73856093) ^ static_cast<std::uint32_t>(cy * 19349663) ^
                                         (frame * 83492791u) ^ static_cast<std::uint32_t>(p.width * 31));
            if ((r & 7u) > 2u) continue;
            const float v = 0.10f + 0.16f * static_cast<float>((r >> 8) & 15u) / 15.0f;
            ui.AddRect(UiRect{static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cell), static_cast<float>(cell)},
                       UiColor{v, v * 1.05f, v * 1.15f, 1.0f});
        }
    }
    const int scale = h >= 44 && w >= 120 ? 2 : 1;
    const std::string text = "NO SIGNAL";
    const int tw = MeasureTextWidth(text, scale);
    const float bx = std::floor((static_cast<float>(w) - static_cast<float>(tw)) * 0.5f);
    const float by = std::floor(static_cast<float>(h) * 0.5f - (scale == 2 ? 10.0f : 6.0f));
    const float bh = scale == 2 ? 24.0f : 13.0f;
    ui.AddRect(UiRect{bx - 5.0f, by - 3.0f, static_cast<float>(tw) + 10.0f, bh}, UiColor{0.0f, 0.0f, 0.0f, 0.88f});
    const bool blink = std::fmod(local, 1.2f) < 0.85f;
    ui.AddText(bx, by, text, blink ? UiColor{0.92f, 0.94f, 0.98f, 1.0f} : UiColor{0.5f, 0.55f, 0.62f, 1.0f}, scale);
    if (scale == 2) {
        const std::string sub = "WAITING FOR SOURCE";
        const int sw = MeasureTextWidth(sub, 1);
        ui.AddText(std::floor((static_cast<float>(w) - static_cast<float>(sw)) * 0.5f), by + 16.0f, sub,
                   UiColor{0.62f, 0.7f, 0.78f, 1.0f}, 1);
    }
}

void Black(const Pane& p) {
    Screens::Frame(p.id).AddRect(UiRect{0.0f, 0.0f, static_cast<float>(p.width), static_cast<float>(p.height)},
                                 UiColor{0.0f, 0.0f, 0.0f, 1.0f});
}

bool RegisterShot(const char* boxName, std::string& viewName) {
    GameObject* box = focusnav::FindBox(boxName);
    const GameObject* camera = FindActiveCamera(SceneService::Roots());
    if (!box || !camera || !camera->camera) return false;
    const dx::XMMATRIX m = ComputeWorldMatrix(*box);
    const float w = dx::XMVectorGetX(dx::XMVector3Length(m.r[0]));
    const float h = dx::XMVectorGetX(dx::XMVector3Length(m.r[1]));
    const float d = dx::XMVectorGetX(dx::XMVector3Length(m.r[2]));
    const dx::XMVECTOR look = dx::XMVector3Normalize(m.r[2]);
    float lx = dx::XMVectorGetX(look);
    float lz = dx::XMVectorGetZ(look);
    const float flat = std::sqrt(lx * lx + lz * lz);
    if (flat < 1e-4f || w < 1e-4f || h < 1e-4f) return false;
    lx /= flat;
    lz /= flat;
    const float tanV = std::tan(dx::XMConvertToRadians(camera->camera->fovYDegrees) * 0.5f);
    const float tanH = tanV * 1.6f;
    const float dist = std::max(w * 0.5f * 1.1f / tanH, h * 0.5f * 1.1f / tanV) + d * 0.5f;
    dx::XMFLOAT3 center{};
    dx::XMStoreFloat3(&center, dx::XMVector3TransformCoord(dx::XMVectorZero(), m));
    const dx::XMFLOAT3 eye{center.x - lx * dist, center.y, center.z - lz * dist};
    viewName = std::string("Cine_") + boxName;
    Views::Register(viewName, eye, center, std::string());
    return true;
}

void BeginCinematic() {
    if (g_cinematicDone || g_cinematic != 0 || !Views::Ready()) return;
    g_shots.clear();
    for (const char* box : kShots) {
        std::string view;
        if (RegisterShot(box, view)) g_shots.push_back(view);
    }
    if (g_shots.empty()) {
        g_cinematicDone = true;
        return;
    }
    g_origin = Views::Current();
    g_cinematic = 1;
    g_cinematicClock = 0.0f;
    g_shot = -1;
}

void UpdateCinematic(float dt) {
    if (g_cinematic == 0) return;
    g_cinematicClock += dt;
    if (g_cinematic == 1) {
        if (g_cinematicClock < kLookDelay) return;
        Views::SetCinematic(true);
        g_cinematic = 2;
        g_cinematicClock = 0.0f;
        g_shot = -1;
    }
    const int shot = static_cast<int>(g_cinematicClock / kShot);
    if (shot >= static_cast<int>(g_shots.size())) {
        Views::SetCinematic(false);
        if (!g_origin.empty() && Views::Has(g_origin)) Views::GoTo(g_origin);
        g_cinematic = 0;
        g_cinematicDone = true;
        return;
    }
    if (shot != g_shot) {
        g_shot = shot;
        Views::GoTo(g_shots[static_cast<size_t>(shot)]);
        Views::Dolly({0.0f, 0.0f, -kPullBack}, kShot, true);
    }
}

}

namespace anomaly::pantallas {

void Init() {
    Shutdown();
    g_state = State::Off;
    g_clock = 0.0f;
    g_time = 0.0f;
    g_cinematicDone = false;
    g_cinematic = 0;
    g_shot = -1;
    g_origin.clear();
    GameObject* root = FindByPath(SceneService::MutableRoots(), "Pantallas");
    if (!root) return;
    int count[4] = {0, 0, 0, 0};
    for (const auto& child : root->children) {
        if (!child || child->meshPath.empty()) continue;
        Pane pane;
        pane.node = child.get();
        pane.submesh = ScreenQuadSubmesh(*child);
        if (pane.submesh < 0) continue;
        pane.label = Label(child->name);
        for (const Fixed& f : kFixed) {
            if (child->name == f.name) {
                pane.width = f.width;
                pane.height = f.height;
            }
        }
        if (pane.width == 0) {
            SurfacePlane plane;
            if (!SubmeshPlaneWorld(*child, pane.submesh, plane)) continue;
            pane.width = std::clamp(static_cast<int>(std::lround(plane.width * kPixelsPerMeter)), 24, 256);
            pane.height = std::clamp(static_cast<int>(std::lround(plane.height * kPixelsPerMeter)), 16, 256);
        }
        pane.delay = DelayFor(child->name, count);
        if (static_cast<size_t>(pane.submesh) < child->submeshMaterials.size()) {
            child->submeshMaterials[static_cast<size_t>(pane.submesh)].materialPath = kScreenMaterial;
        }
        pane.id = Screens::Create(std::string("P_") + child->name, pane.width, pane.height);
        if (pane.id == kNoScreen) continue;
        Screens::SetClearColor(pane.id, UiColor::Rgb(0.0f, 0.0f, 0.0f));
        g_panes.push_back(pane);
    }
    Log::Info(L"[pantallas] " + std::to_wstring(g_panes.size()) + L" pantallas listas");
}

void Shutdown() {
    if (g_cinematic == 2) Views::SetCinematic(false);
    g_cinematic = 0;
    g_shots.clear();
    for (const Pane& p : g_panes) {
        if (p.node && p.shown) Screens::Hide(p.node);
    }
    g_panes.clear();
}

UiDrawList* Claim(const char* name) {
    if (g_state != State::Signal) return nullptr;
    for (Pane& p : g_panes) {
        if (p.node && p.node->name == name) {
            p.claimed = true;
            return &Screens::Frame(p.id);
        }
    }
    return nullptr;
}
bool Size(const char* name, int& width, int& height) {
    for (const Pane& p : g_panes) {
        if (p.node && p.node->name == name) {
            width = p.width;
            height = p.height;
            return true;
        }
    }
    return false;
}

bool Busy() { return g_cinematic != 0; }

void Update(float dt, bool mains) {
    if (g_panes.empty()) return;
    const float step = GameFlow::Paused() ? 0.0f : dt;
    for (Pane& p : g_panes) {
        if (!p.shown) {
            Screens::Show(p.id, p.node, p.submesh);
            p.shown = true;
        }
    }
    g_clock += step;

    if (!mains) {
        if (g_cinematic == 2) Views::SetCinematic(false);
        g_cinematic = 0;
        g_state = State::Off;
        g_time = 0.0f;
        for (Pane& p : g_panes) {
            p.claimed = false;
            Black(p);
        }
        return;
    }

    if (g_state == State::Off) {
        g_state = State::Boot;
        g_time = 0.0f;
        BeginCinematic();
    }
    g_time += step;
    if (g_state == State::Boot && g_time >= BootEnd()) g_state = State::Signal;
    if (step > 0.0f) UpdateCinematic(step);

    for (Pane& p : g_panes) {
        if (p.claimed) {
            p.claimed = false;
            continue;
        }
        const float local = g_time - p.delay;
        if (local < 0.0f) {
            Black(p);
            continue;
        }
        UiDrawList& ui = Screens::Frame(p.id);
        Black(p);
        if (local < kBootSeconds + kSettleSeconds * 0.4f) {
            PaintBoot(ui, p, local);
        } else {
            PaintNoSignal(ui, p, local);
        }
    }
}

}

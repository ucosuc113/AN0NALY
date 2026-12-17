#include "SplitView.h"
#include "SafeArea.h"
#include "Accent.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Rendering/SceneViews.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiService.h"

#include <algorithm>
#include <vector>
#include <cmath>
#include <string>

using namespace strace;

namespace anomaly {

namespace {

constexpr const char* kPaneCameraPath = "CameraViews/Panel/PaneCamera";
constexpr float kRatio = 0.35f;
constexpr float kOpenSeconds = 0.45f;
constexpr const char* kLabel = "CONTROL PANEL";
const UiColor kLine{0.30f, 0.30f, 0.33f, 1.0f};
const UiColor kLabelColor{0.50f, 0.50f, 0.53f, 1.0f};
const UiColor& kAccent = anomaly::accent::Slot();
const UiColor kBlack{0.0f, 0.0f, 0.0f, 1.0f};

struct Claimed {
    std::string view;
    const GameObject* camera;
    std::string label;
};

struct State {
    SceneViewId view = kNoSceneView;
    const GameObject* camera = nullptr;
    const GameObject* panel = nullptr;
    std::string label = kLabel;
    std::vector<Claimed> claims;
    bool open = false;
    float openT = 0.0f;
    int width = 0;
    int height = 0;
};

State& Get() {
    static State state;
    return state;
}

int PaneHeightFor(float screenHeight) {
    return static_cast<int>(std::lround(screenHeight * kRatio));
}

void EnsureView(State& state) {
    const int w = static_cast<int>(UiService::Width());
    const int h = PaneHeightFor(UiService::Height());
    if (w <= 0 || h <= 0) return;
    if (state.view != kNoSceneView && state.width == w && state.height == h) return;

    state.view = SceneViews::Create("PanelPane", w, h);
    state.width = w;
    state.height = h;
}

}

void SplitView::Reset() {
    State& state = Get();
    state.open = false;
    state.openT = 0.0f;
    state.view = kNoSceneView;
    state.width = 0;
    state.height = 0;
    state.camera = nullptr;
    state.panel = nullptr;
    state.label = kLabel;
    state.claims.clear();
}

void SplitView::Claim(const std::string& view, const GameObject* camera, const std::string& label) {
    if (!camera) return;
    State& state = Get();
    for (Claimed& claim : state.claims) {
        if (claim.view == view) {
            claim.camera = camera;
            claim.label = label;
            return;
        }
    }
    state.claims.push_back({view, camera, label});
}

bool SplitView::Claims(const std::string& view) {
    for (const Claimed& claim : Get().claims) {
        if (claim.view == view) return true;
    }
    return false;
}

void SplitView::OpenClaimed(const std::string& view) {
    State& state = Get();
    for (const Claimed& claim : state.claims) {
        if (claim.view != view) continue;
        state.camera = claim.camera;
        state.label = claim.label;
        if (state.open) return;
        state.open = true;
        state.openT = 0.0f;
        EnsureView(state);
        SceneViews::Show(state.view, state.camera);
        return;
    }
}

void SplitView::Install(GameObject* owner) {
    (void)owner;
    Reset();
    State& state = Get();

    state.camera = FindByPath(SceneService::Roots(), kPaneCameraPath);
    state.panel = state.camera;
    if (!state.camera) {
        Log::Warn(L"[m4] no hay camara de franja en CameraViews/Panel/PaneCamera: la vista del "
                  L"panel se queda a pantalla completa");
        return;
    }
    if (!state.camera->camera.has_value()) {
        Log::Error(L"[m4] CameraViews/Panel/PaneCamera no tiene componente de camara");
        state.camera = nullptr;
        state.panel = nullptr;
        return;
    }
    Log::Info(L"[m4] pantalla partida lista");
}

bool SplitView::Ready() { return Get().camera != nullptr; }

void SplitView::Open() {
    State& state = Get();
    if (!state.panel || state.open) return;
    state.camera = state.panel;
    state.label = kLabel;
    state.open = true;
    state.openT = 0.0f;
    EnsureView(state);
    SceneViews::Show(state.view, state.camera);
    Log::Info(L"[m4] franja del panel abierta");
}

void SplitView::Close() {
    State& state = Get();
    if (!state.open) return;
    state.open = false;
    state.openT = 0.0f;
    SceneViews::Hide(state.view);
}

bool SplitView::IsOpen() { return Get().open; }

const GameObject* SplitView::PaneCamera() { return Get().camera; }

float SplitView::PaneHeight() { return static_cast<float>(PaneHeightFor(UiService::Height())); }

float SplitView::SlideOffset() {
    const float left = 1.0f - std::clamp(Get().openT, 0.0f, 1.0f);
    return std::floor(PaneHeight() * left * left * left);
}

float SplitView::PaneTop() { return SafeArea::Get().bottom - PaneHeight(); }

bool SplitView::CursorInPane(float y) {
    const State& state = Get();
    if (!state.open || state.openT < 1.0f) return false;
    return y >= PaneTop();
}

void SplitView::Draw(UiDrawList& ui, float deltaSeconds) {
    State& state = Get();
    if (!state.open) return;

    EnsureView(state);
    if (state.view != kNoSceneView) SceneViews::Show(state.view, state.camera);

    if (state.openT < 1.0f) {
        state.openT = std::min(state.openT + deltaSeconds / kOpenSeconds, 1.0f);
    }

    const float w = UiService::Width();
    const float top = PaneTop();
    const float paneH = PaneHeight();
    const TextureHandle pane = SceneViews::Texture(state.view);
    if (pane != TextureHandle::None) {
        ui.AddTexturedRect(pane, UiRect{0.0f, top + SlideOffset(), w, paneH});
    } else {
        ui.AddRect(UiRect{0.0f, top, w, paneH}, kBlack);
    }
    const SafeArea safe = SafeArea::Get();
    const float below = safe.bottom + SlideOffset();
    if (below < UiService::Height()) ui.AddRect(UiRect{0.0f, below, w, UiService::Height() - below}, kBlack);
    ui.AddRect(UiRect{0.0f, top - 2.0f, w, 3.0f}, kBlack);
    const float lineW = std::floor(w * state.openT / 2.0f) * 2.0f;
    if (lineW > 0.0f) {
        ui.AddRect(UiRect{(w - lineW) * 0.5f, top - 1.0f, lineW, 1.0f}, kLine);
    }
    const float reveal = std::clamp((state.openT - 0.4f) / 0.6f, 0.0f, 1.0f);
    if (reveal <= 0.0f) return;
    ui.AddRect(UiRect{safe.left, top - 1.0f, 8.0f, 1.0f}, kAccent);
    ui.AddRect(UiRect{safe.right - 8.0f, top - 1.0f, 8.0f, 1.0f}, kAccent);
    const float textW = static_cast<float>(MeasureTextWidth(state.label, 1));
    const float tabX = std::floor((w - textW) * 0.5f) - 7.0f;
    const float tabY = top - 11.0f;
    const float tabW = textW + 14.0f;
    const float tabH = 11.0f;
    ui.AddRect(UiRect{tabX, tabY, tabW, tabH}, kBlack);
    ui.AddRect(UiRect{tabX, tabY, tabW, 1.0f}, kLine);
    ui.AddRect(UiRect{tabX, tabY + tabH - 1.0f, tabW, 1.0f}, kLine);
    ui.AddRect(UiRect{tabX, tabY, 1.0f, tabH}, kLine);
    ui.AddRect(UiRect{tabX + tabW - 1.0f, tabY, 1.0f, tabH}, kLine);
    ui.AddRect(UiRect{tabX - 5.0f, top - 1.0f, 3.0f, 1.0f}, kAccent);
    ui.AddRect(UiRect{tabX + tabW + 2.0f, top - 1.0f, 3.0f, 1.0f}, kAccent);
    ui.AddText(std::floor((w - textW) * 0.5f), tabY + 2.0f, state.label, kLabelColor);
    const float rx = safe.left + 3.0f;
    const float ry = top + 4.0f;
    const float rw = safe.right - safe.left - 6.0f;
    const float rh = safe.bottom - ry - 3.0f;
    constexpr float kArm = 5.0f;
    const float xs[2] = {rx, rx + rw - 1.0f};
    const float ys[2] = {ry, ry + rh - 1.0f};
    for (int cx = 0; cx < 2; ++cx) {
        for (int cy = 0; cy < 2; ++cy) {
            const float x = xs[cx];
            const float y = ys[cy];
            const float armX = cx == 0 ? x : x - kArm + 1.0f;
            const float armY = cy == 0 ? y : y - kArm + 1.0f;
            ui.AddRect(UiRect{armX, y, kArm, 1.0f}, kAccent);
            ui.AddRect(UiRect{x, armY, 1.0f, kArm}, kAccent);
        }
    }
}

}

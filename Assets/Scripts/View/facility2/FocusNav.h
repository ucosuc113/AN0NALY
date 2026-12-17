#pragma once

#include "../../Services/GameFlow.h"
#include "../../Services/HudOverlays.h"
#include "../../Services/SplitView.h"
#include "../../Services/ViewTravel.h"
#include "../../Services/Views.h"

#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/UI/UiService.h"

#include <DirectXMath.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace anomaly::focusnav {

struct Look {
    const char* box;
    DirectX::XMFLOAT3 eye;
    DirectX::XMFLOAT3 target;
};

inline const Look kLooks[] = {
    {"Ventanal", {0.0f, 0.2f, -3.6f}, {0.0f, 0.1f, 27.0f}},
    {"Ventanal_Refri", {54.2f, 0.3f, 2.0f}, {54.2f, -0.5f, 19.0f}},
};

inline const std::vector<std::vector<std::string>> kChains = {
    {"Mesa_Refri", "Mesa_Encendido", "Mesa_Potencia"},
    {"Monitor1", "Monitor2", "Monitor3", "Monitor4", "Monitor5"},
    {"Pantalla_Iny1", "Pantalla_Iny2", "Pantalla_InyAxial", "Pantalla_Iny4", "Pantalla_Iny5"},
    {"Imanes_Descarga", "Imanes_Sectores"},
    {"Potencia_Lineas", "Potencia_Pantalla"},
    {"Bomba1", "Bomba2", "Bomba3", "Bomba4", "Tanques"},
    {"Monitor_Refri1", "Monitor_Refri2", "Monitor_Refri3"},
};

struct StripSet {
    const char* camera;
    const char* label;
    std::vector<std::string> boxes;
};

inline const std::vector<StripSet> kStrips = {
    {"Vistas/Reactor_Cam", "REACTOR",
     {"Mesa_Refri", "Mesa_Encendido", "Mesa_Potencia", "Pantalla_Iny1", "Pantalla_Iny2", "Pantalla_InyAxial",
      "Pantalla_Iny4", "Pantalla_Iny5", "Imanes_Descarga", "Imanes_Sectores"}},
    {"Vistas/Reactor_Cam_B", "REACTOR",
     {"Bomba1", "Bomba2", "Bomba3", "Bomba4", "Tanques", "Monitor_Refri1", "Monitor_Refri2", "Monitor_Refri3"}},
};

inline constexpr float kAspect = 1.6f;
inline constexpr float kMargin = 1.2f;
inline constexpr float kMaxPitch = 50.0f;
inline constexpr float kEyeCeiling = 0.9f;
inline constexpr float kBackBand = 0.09f;

inline void InstallStrips() {
    SplitView::Reset();
    for (const StripSet& set : kStrips) {
        const strace::GameObject* camera = strace::FindByPath(strace::SceneService::Roots(), set.camera);
        if (!camera) continue;
        for (const std::string& box : set.boxes) SplitView::Claim(box, camera, set.label);
    }
}

inline strace::GameObject* FindBox(const std::string& name) {
    strace::GameObject* root = strace::FindByPath(strace::SceneService::MutableRoots(), "Enfoque");
    if (!root) return nullptr;
    for (const auto& group : root->children) {
        if (!group) continue;
        for (const auto& box : group->children) {
            if (box && box->name == name) return box.get();
        }
    }
    return nullptr;
}

inline bool Framing(const strace::GameObject& box, DirectX::XMFLOAT3& eye, DirectX::XMFLOAT3& target) {
    using namespace DirectX;
    for (const Look& look : kLooks) {
        if (box.name == look.box) {
            eye = look.eye;
            target = look.target;
            return true;
        }
    }
    const strace::GameObject* camera = strace::FindActiveCamera(strace::SceneService::Roots());
    const float fovY = camera && camera->camera ? camera->camera->fovYDegrees : 52.0f;
    const XMMATRIX m = strace::ComputeWorldMatrix(box);
    const float w = XMVectorGetX(XMVector3Length(m.r[0]));
    const float h = XMVectorGetX(XMVector3Length(m.r[1]));
    const float d = XMVectorGetX(XMVector3Length(m.r[2]));
    if (w < 1e-4f || h < 1e-4f || d < 1e-4f) return false;

    const XMVECTOR look = XMVector3Normalize(m.r[2]);
    const float lx = XMVectorGetX(look), ly = XMVectorGetY(look), lz = XMVectorGetZ(look);
    const float maxPitch = XMConvertToRadians(kMaxPitch);
    float pitch = std::asin(std::clamp(-ly, -1.0f, 1.0f));
    const float yaw = std::atan2(lx, lz);
    if (pitch > maxPitch) pitch = maxPitch;

    const bool strip = SplitView::Claims(box.name);
    float lo = 0.0f, hi = 1.0f;
    if (strip && strace::UiService::Height() > 0.0f) {
        hi = std::clamp(SplitView::PaneTop() / strace::UiService::Height(), 0.3f, 1.0f);
        lo = kBackBand;
    }
    const float usable = hi - lo;
    const float centerNdc = 1.0f - (lo + hi);

    const XMVECTOR center = XMVector3TransformCoord(XMVectorZero(), m);
    const float tanV = std::tan(XMConvertToRadians(fovY) * 0.5f);
    const float tanH = tanV * kAspect;
    const float dist = std::max(w * 0.5f * kMargin / tanH, h * 0.5f * kMargin / (tanV * usable)) + d * 0.5f;

    const float reach = (kEyeCeiling - XMVectorGetY(center)) / dist;
    if (reach < std::sin(pitch)) pitch = std::asin(std::clamp(reach, 0.0f, 1.0f));

    const XMVECTOR forward = XMVectorSet(std::sin(yaw) * std::cos(pitch), -std::sin(pitch),
                                         std::cos(yaw) * std::cos(pitch), 0.0f);
    const XMVECTOR eyeV = center - forward * dist;
    float aimPitch = pitch;
    if (strip) aimPitch = std::min(pitch + std::atan(centerNdc * tanV), XMConvertToRadians(80.0f));
    const XMVECTOR aim = XMVectorSet(std::sin(yaw) * std::cos(aimPitch), -std::sin(aimPitch),
                                     std::cos(yaw) * std::cos(aimPitch), 0.0f);
    XMStoreFloat3(&eye, eyeV);
    XMStoreFloat3(&target, eyeV + aim * dist);
    if (!strip) XMStoreFloat3(&target, center);
    return true;
}

inline bool Enter(const strace::GameObject& box) {
    DirectX::XMFLOAT3 eye{}, target{};
    if (!Framing(box, eye, target)) return false;
    Views::Register(box.name, eye, target, box.parent ? box.parent->name : std::string());
    view_travel::Go(box.name);
    return true;
}

inline const std::vector<std::string>* ChainOf(const std::string& name) {
    for (const auto& chain : kChains) {
        if (std::find(chain.begin(), chain.end(), name) != chain.end()) return &chain;
    }
    return nullptr;
}

inline bool Neighbors(const std::string& name, std::string& prev, std::string& next) {
    prev.clear();
    next.clear();
    const std::vector<std::string>* chain = ChainOf(name);
    if (!chain) return false;
    const strace::GameObject* here = FindBox(name);
    if (!here) return false;
    using namespace DirectX;
    const XMMATRIX hereM = strace::ComputeWorldMatrix(*here);
    const float yaw = std::atan2(XMVectorGetX(hereM.r[2]), XMVectorGetZ(hereM.r[2]));
    const float rx = std::cos(yaw), rz = -std::sin(yaw);

    struct Item {
        float along;
        std::string name;
    };
    std::vector<Item> items;
    for (const std::string& other : *chain) {
        const strace::GameObject* box = FindBox(other);
        if (!box) continue;
        const XMFLOAT3 p = strace::ComputeWorldPosition(*box);
        items.push_back({p.x * rx + p.z * rz, other});
    }
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.along < b.along; });
    for (size_t i = 0; i < items.size(); ++i) {
        if (items[i].name != name) continue;
        if (i > 0) prev = items[i - 1].name;
        if (i + 1 < items.size()) next = items[i + 1].name;
        return true;
    }
    return false;
}

inline void Update(float dt, bool blocked) {
    std::string prev, next;
    const bool inChain = Neighbors(Views::Current(), prev, next);
    const bool wanted = inChain && !blocked && GameFlow::Current() == GameFlow::Stage::Playing &&
                        !GameFlow::Paused() && !Views::Cinematic() && !view_travel::Busy();
    const float area = SplitView::IsOpen() ? SplitView::PaneTop() : strace::UiService::Height();
    const int go = DrawNavArrows(dt, wanted, !prev.empty(), !next.empty(), area);
    if (go < 0 && !prev.empty()) {
        if (const strace::GameObject* box = FindBox(prev)) Enter(*box);
    } else if (go > 0 && !next.empty()) {
        if (const strace::GameObject* box = FindBox(next)) Enter(*box);
    }
}

}
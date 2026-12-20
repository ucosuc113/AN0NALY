#include "GhostFrame.h"
#include "Accent.h"

#include "TransformMath.h"

#include "Engine/Rendering/MaterialCache.h"
#include "Engine/Rendering/MeshCache.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

using namespace strace;
using namespace DirectX;

namespace anomaly::ghost_frame {

namespace {

constexpr float kMargin = 0.012f;
constexpr const wchar_t* kMaterial = L"Assets/Materials/HoverFrame.strmat";
constexpr const wchar_t* kGuideMaterial = L"Assets/Materials/GuideFrame.strmat";

const MeshData* MeshOf(const GameObject& node) {
    MeshCache* meshes = SceneService::Meshes();
    if (!meshes || node.meshPath.empty()) return nullptr;
    return meshes->Resolve(SceneService::ProjectRoot(), node.meshPath).mesh;
}

void Collect(const GameObject& node, std::vector<const GameObject*>& out) {
    if (!node.active) return;
    if (MeshOf(node)) out.push_back(&node);
    for (const auto& child : node.children) {
        if (child) Collect(*child, out);
    }
}

struct Box {
    XMFLOAT3 center{};
    XMFLOAT3 axis[3]{};
    float half[3]{};
};

bool Fit(const std::vector<const GameObject*>& meshes, FXMMATRIX frame, Box& out) {
    const XMMATRIX back = XMMatrixInverse(nullptr, frame);
    XMVECTOR lo = XMVectorReplicate(1e9f), hi = XMVectorReplicate(-1e9f);
    for (const GameObject* node : meshes) {
        const MeshData& mesh = *MeshOf(*node);
        const XMMATRIX m = ComputeWorldMatrix(*node) * back;
        for (int i = 0; i < 8; ++i) {
            const XMVECTOR corner = XMVectorSet((i & 1) ? mesh.boundsMax.x : mesh.boundsMin.x,
                                                (i & 2) ? mesh.boundsMax.y : mesh.boundsMin.y,
                                                (i & 4) ? mesh.boundsMax.z : mesh.boundsMin.z, 1.0f);
            const XMVECTOR p = XMVector3TransformCoord(corner, m);
            lo = XMVectorMin(lo, p);
            hi = XMVectorMax(hi, p);
        }
    }
    XMStoreFloat3(&out.center, XMVector3TransformCoord((lo + hi) * 0.5f, frame));
    XMFLOAT3 size;
    XMStoreFloat3(&size, hi - lo);
    const float local[3] = {size.x, size.y, size.z};
    for (int i = 0; i < 3; ++i) {
        const float scale = XMVectorGetX(XMVector3Length(frame.r[i]));
        if (scale < 1e-6f) return false;
        XMStoreFloat3(&out.axis[i], XMVectorScale(frame.r[i], 1.0f / scale));
        out.half[i] = local[i] * scale * 0.5f;
    }
    return true;
}
bool FitPane(const std::vector<const GameObject*>& meshes, Box& out) {
    if (!Fit(meshes, XMMatrixIdentity(), out)) return false;
    out.center.y -= 0.015f;
    out.half[0] = std::max(out.half[0] - 0.04f, 0.01f);
    out.half[1] = std::max(out.half[1] - 0.055f, 0.01f);
    out.half[2] = 0.004f;
    return true;
}

bool FitCube(const GameObject& node, Box& out) {
    const XMMATRIX m = ComputeWorldMatrix(node);
    XMStoreFloat3(&out.center, XMVector3TransformCoord(XMVectorZero(), m));
    for (int i = 0; i < 3; ++i) {
        const float scale = XMVectorGetX(XMVector3Length(m.r[i]));
        if (scale < 1e-6f) return false;
        XMStoreFloat3(&out.axis[i], XMVectorScale(m.r[i], 1.0f / scale));
        out.half[i] = scale * 0.5f;
    }
    return true;
}

GameObject* GhostOf(GameObject& owner, const char* name, const wchar_t* material) {
    for (const auto& child : owner.children) {
        if (child && child->name == name) return child.get();
    }
    auto node = std::make_unique<GameObject>();
    node->name = name;
    node->primitive = PrimitiveType::Cube;
    node->materialPath = material;
    node->castShadows = false;
    node->active = false;
    node->parent = &owner;
    owner.children.push_back(std::move(node));
    return owner.children.back().get();
}

}

static bool Draw(GameObject& owner, const GameObject* target, float intensity, const char* name, const wchar_t* materialPath,
          const XMFLOAT3& tint, int* loadTries = nullptr) {
    GameObject* ghost = GhostOf(owner, name, materialPath);
    ghost->active = false;
    if (!target || intensity <= 0.0f) return false;

    std::vector<const GameObject*> meshes;
    Collect(*target, meshes);
    const bool cube = target->primitive == PrimitiveType::Cube && !MeshOf(*target);
    if (meshes.empty() && !cube) return false;

    Box box;
    if (cube) {
        if (!FitCube(*target, box)) return false;
    } else if (target->name == "Crystal") {
        if (!FitPane(meshes, box)) return false;
    } else {
        const GameObject& frame = meshes.size() == 1 ? *meshes.front() : *target;
        if (!Fit(meshes, ComputeWorldMatrix(frame), box)) return false;
        for (float& half : box.half) half += kMargin;
    }

    XMMATRIX world = XMMatrixIdentity();
    for (int i = 0; i < 3; ++i) world.r[i] = XMVectorScale(XMLoadFloat3(&box.axis[i]), box.half[i] * 2.0f);
    if (XMVectorGetX(XMMatrixDeterminant(world)) < 0.0f) world.r[0] = XMVectorNegate(world.r[0]);
    world.r[3] = XMVectorSetW(XMLoadFloat3(&box.center), 1.0f);
    if (!DecomposeTo(world * XMMatrixInverse(nullptr, ComputeWorldMatrix(owner)), ghost->transform)) return false;

    MaterialCache* materials = SceneService::Materials();
    Material* material = materials ? materials->GetMutable(materialPath) : nullptr;
    if (!material) {
        if (loadTries && (*loadTries)++ >= 30) return false;
        ghost->active = true;
        return false;
    }
    material->albedoColor.x = tint.x;
    material->albedoColor.y = tint.y;
    material->albedoColor.z = tint.z;
    material->userParams[0] = {box.center.x, box.center.y, box.center.z, intensity};
    for (int i = 0; i < 3; ++i) {
        material->userParams[1 + i] = {box.axis[i].x, box.axis[i].y, box.axis[i].z, box.half[i]};
    }
    ghost->active = true;
    return true;
}

GameObject* g_owner = nullptr;

void Show(GameObject& owner, const GameObject* target, float intensity) {
    g_owner = &owner;
    const auto& c = accent::Slot();
    Draw(owner, target, intensity, kName, kMaterial, XMFLOAT3{c.r, c.g, c.b});
}

void Forget() { g_owner = nullptr; }

bool ShowGuide(GameObject& requested, const GameObject* target) {
    GameObject& owner = g_owner ? *g_owner : requested;
    static int tries = 0;
    return Draw(owner, target, 1.0f, kGuideName, kGuideMaterial, XMFLOAT3{1.0f, 0.80f, 0.30f}, &tries);
}

}

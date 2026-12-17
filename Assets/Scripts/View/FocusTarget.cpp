#include "../Services/ViewTravel.h"
#include "../Data/EmergencyLayout.h"
#include "../Services/GameWorld.h"
#include "../Services/Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/Text.h"

#include <DirectXMath.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;
using namespace anomaly::emergency;

namespace {

constexpr float kAspect = 1.6f;
constexpr float kMargin = 1.2f;
constexpr float kMaxPitch = 50.0f;

struct Route {
    const char* from;
    const char* to;
};

std::vector<Route> RoutesFor(const GameObject& node) {
    const std::string& name = node.name;
    const std::string parent = node.parent ? node.parent->name : std::string();
    if (name == "Crystal") return {{"Room", "WindowNear"}};
    if (name == "DoorFocus") return {{"Room", kViewRoom}};
    if (name == "ConsoleFocus") return {{"Room", kViewRoom}, {kViewRoom, kViewPanel}};
    if (name == "MonitorFocus") {
        if (parent == kMonitorRight) return {{kViewRoom, kViewCooling}};
        if (parent == kMonitorLeft) return {{kViewRoom, kViewCore}};
        if (parent == kMonitorUp) return {{kViewRoom, kViewEnvelope}};
    }
    return {};
}

bool InFocusGroup(const GameObject& node) {
    return node.parent && node.parent->parent && node.parent->parent->name == "Enfoque";
}

bool FramingFor(const GameObject& box, DirectX::XMFLOAT3& eye, DirectX::XMFLOAT3& target) {
    using namespace DirectX;
    const GameObject* camera = FindActiveCamera(SceneService::Roots());
    const float fovY = camera && camera->camera ? camera->camera->fovYDegrees : 52.0f;
    const XMMATRIX m = ComputeWorldMatrix(box);
    const float w = XMVectorGetX(XMVector3Length(m.r[0]));
    const float h = XMVectorGetX(XMVector3Length(m.r[1]));
    const float d = XMVectorGetX(XMVector3Length(m.r[2]));
    if (w < 1e-4f || h < 1e-4f || d < 1e-4f) return false;
    XMVECTOR look = XMVector3Normalize(m.r[2]);
    const float lx = XMVectorGetX(look), ly = XMVectorGetY(look), lz = XMVectorGetZ(look);
    const float maxPitch = XMConvertToRadians(kMaxPitch);
    if (std::asin(std::clamp(-ly, -1.0f, 1.0f)) > maxPitch) {
        const float flat = std::sqrt(lx * lx + lz * lz);
        if (flat > 1e-4f) {
            look = XMVectorSet(lx / flat * std::cos(maxPitch), -std::sin(maxPitch),
                               lz / flat * std::cos(maxPitch), 0.0f);
        }
    }
    const XMVECTOR center = XMVector3TransformCoord(XMVectorZero(), m);
    const float tanV = std::tan(XMConvertToRadians(fovY) * 0.5f);
    const float tanH = tanV * kAspect;
    const float dist = std::max(w * 0.5f * kMargin / tanH, h * 0.5f * kMargin / tanV) + d * 0.5f;
    XMStoreFloat3(&target, center);
    XMStoreFloat3(&eye, center - look * dist);
    return true;
}

} // namespace

class FocusTarget : public IScript, public Interactable {
public:
    void OnStart() override {
        if (InFocusGroup(*gameObject)) {
            m_dynamic = true;
            m_from = gameObject->parent->name;
            GameWorld::Register(gameObject, this);
            return;
        }
        m_routes = RoutesFor(*gameObject);
        if (m_routes.empty()) {
            Log::Error(L"[r6b] FocusTarget en '" + Utf8ToWide(gameObject->name) +
                       L"': no tiene rutas para ese nombre - queda apagado");
            return;
        }
        GameWorld::Register(gameObject, this);
    }

    void OnDestroy() override { GameWorld::Unregister(gameObject); }

    void OnUpdate(float) override {
        if (m_nearRegistered || gameObject->name != "Crystal" || !Views::Ready()) return;
        const GameObject* window = FindByPath(SceneService::Roots(), "CameraViews/Window");
        if (!window) return;
        const DirectX::XMFLOAT3 p = ComputeWorldPosition(*window);
        Views::Register("WindowNear", {p.x, p.y, p.z + 0.45f}, {p.x, p.y, p.z + 1.45f}, "Room");
        m_nearRegistered = true;
    }

    bool InteractEnabled() const override {
        if (m_dynamic) return !Views::Cinematic() && Views::Current() == m_from;
        const char* to = Target();
        return to && !Views::Cinematic() && Views::Has(to);
    }

    void OnClicked(const RaycastHit&) override {
        if (Views::Cinematic()) return;
        if (m_dynamic) {
            DirectX::XMFLOAT3 eye{}, target{};
            if (!FramingFor(*gameObject, eye, target)) return;
            Views::Register(gameObject->name, eye, target, m_from);
            view_travel::Go(gameObject->name);
            return;
        }
        if (const char* to = Target()) view_travel::Go(to);
    }

private:
    const char* Target() const {
        for (const Route& route : m_routes) {
            if (Views::Current() == route.from) return route.to;
        }
        return nullptr;
    }

    std::vector<Route> m_routes;
    std::string m_from;
    bool m_dynamic = false;
    bool m_nearRegistered = false;
};

STRACE_REGISTER_SCRIPT(FocusTarget)
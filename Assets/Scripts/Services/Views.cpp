#include "Views.h"

#include "Pointer.h"
#include "SplitView.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Gameplay/Tween.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Text.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <unordered_map>

using namespace strace;

namespace anomaly {

namespace {

struct Placement {
    DirectX::XMFLOAT3 position{0.0f, 0.0f, 0.0f};
    DirectX::XMFLOAT3 rotation{0.0f, 0.0f, 0.0f};
};

struct ViewsState {
    GameObject* camera = nullptr;
    GameObject* root = nullptr;
    std::string current;
    std::string home = "Room";
    bool cinematic = false;

    std::unordered_map<std::string, Placement> registered;
    std::unordered_map<std::string, std::string> parents;

    Placement base;
    bool hasBase = false;

    DirectX::XMFLOAT3 dollyTarget{0.0f, 0.0f, 0.0f};
    float dollyTime = 0.0f;
    bool dollyLinear = false;
    float dollyT = 0.0f;

    float shakeAmount = 0.0f;
    float shakeTime = 0.0f;
    float shakeT = 0.0f;
    DirectX::XMFLOAT3 shakeOffset{0.0f, 0.0f, 0.0f};
    float shakeStep = 0.0f;
};

ViewsState& State() {
    static ViewsState state;
    return state;
}

GameObject* MarkerNamed(GameObject* root, const std::string& name) {
    if (!root) return nullptr;
    for (const auto& child : root->children) {
        if (child && child->name == name) return child.get();
    }
    return nullptr;
}
void CameraAxes(const GameObject& camera, DirectX::XMFLOAT3& right, DirectX::XMFLOAT3& up,
                DirectX::XMFLOAT3& forward) {
    const DirectX::XMMATRIX world = ComputeWorldRotationTranslation(camera);
    DirectX::XMStoreFloat3(&right, DirectX::XMVector3Normalize(world.r[0]));
    DirectX::XMStoreFloat3(&up, DirectX::XMVector3Normalize(world.r[1]));
    DirectX::XMStoreFloat3(&forward, DirectX::XMVector3Normalize(world.r[2]));
}
DirectX::XMFLOAT3 EulerLookingAt(const DirectX::XMFLOAT3& from, const DirectX::XMFLOAT3& to) {
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float dz = to.z - from.z;
    const float length = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (length < 1e-6f) return {0.0f, 0.0f, 0.0f};

    const float fx = dx / length, fy = dy / length, fz = dz / length;
    constexpr float kToDegrees = 57.2957795f;
    const float pitch = std::asin(std::clamp(-fy, -1.0f, 1.0f)) * kToDegrees;
    const float yaw = std::atan2(fx, fz) * kToDegrees;
    return {pitch, yaw, 0.0f};
}

float Signed01() {
    return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX) * 2.0f - 1.0f;
}

void Apply() {
    ViewsState& state = State();
    if (!state.camera || !state.hasBase) return;

    DirectX::XMFLOAT3 right{1.0f, 0.0f, 0.0f}, up{0.0f, 1.0f, 0.0f}, forward{0.0f, 0.0f, 1.0f};
    for (int i = 0; i < 3; ++i) state.camera->transform.rotation[i] = (&state.base.rotation.x)[i];
    CameraAxes(*state.camera, right, up, forward);

    const float u = state.dollyTime > 0.0f ? state.dollyT / state.dollyTime : 0.0f;
    const float k = state.dollyLinear ? u : EaseValue(Transition::Sine, Easing::InOut, u);
    const DirectX::XMFLOAT3& d = state.dollyTarget;
    const DirectX::XMFLOAT3& s = state.shakeOffset;

    state.camera->transform.position[0] =
        state.base.position.x + (right.x * d.x + up.x * d.y + forward.x * d.z) * k + s.x;
    state.camera->transform.position[1] =
        state.base.position.y + (right.y * d.x + up.y * d.y + forward.y * d.z) * k + s.y;
    state.camera->transform.position[2] =
        state.base.position.z + (right.z * d.x + up.z * d.y + forward.z * d.z) * k + s.z;
}

}

void Views::SetContext(GameObject* camera, GameObject* viewsRoot) {
    ViewsState& state = State();
    state.camera = camera;
    state.root = viewsRoot;
    state.current.clear();

    state.cinematic = false;
    GoTo(state.home);
}

void Views::ClearContext() {
    ViewsState& state = State();
    state.camera = nullptr;
    state.root = nullptr;
    state.current.clear();
    state.hasBase = false;
}

bool Views::Ready() { return State().camera != nullptr && State().root != nullptr; }

bool Views::GoTo(const std::string& view) {
    ViewsState& state = State();
    if (!state.camera || !state.root) return false;
    const GameObject* marker = MarkerNamed(state.root, view);
    const auto registered = state.registered.find(view);
    if (!marker && registered == state.registered.end()) {
        Log::Warn(L"[r1] no hay vista de camara '" + Utf8ToWide(view) + L"'");
        return false;
    }
    if (state.current == view) return true;

    if (marker) {

        state.base.position = ComputeWorldPosition(*marker);
        state.base.rotation = {marker->transform.rotation[0], marker->transform.rotation[1],
                               marker->transform.rotation[2]};
    } else {

        state.base = registered->second;
    }
    state.hasBase = true;

    state.dollyTarget = {0.0f, 0.0f, 0.0f};
    state.dollyTime = 0.0f;
    state.dollyT = 0.0f;
    state.shakeAmount = 0.0f;
    state.shakeOffset = {0.0f, 0.0f, 0.0f};
    Apply();

    state.current = view;

    if (view == "Panel") {
        SplitView::Open();
    } else if (SplitView::Claims(view)) {
        SplitView::OpenClaimed(view);
    } else {
        SplitView::Close();
    }

    Pointer::Clear();
    Log::Info(L"[r1] vista: " + Utf8ToWide(view));
    return true;
}

void Views::Pose(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target, float roll) {
    ViewsState& state = State();
    if (!state.camera) return;
    if (state.current != "Cine") {
        SplitView::Close();
        Pointer::Clear();
        state.current = "Cine";
    }
    state.base.position = eye;
    state.base.rotation = EulerLookingAt(eye, target);
    state.base.rotation.z = roll;
    state.hasBase = true;
    state.dollyTarget = {0.0f, 0.0f, 0.0f};
    state.dollyTime = 0.0f;
    state.dollyT = 0.0f;
}

void Views::SetCinematic(bool on) { State().cinematic = on; }
bool Views::Cinematic() { return State().cinematic; }

void Views::Back() {

    if (State().cinematic) return;
    GoTo(ParentOf(State().current));
}

std::string Views::ParentOf(const std::string& view) {
    ViewsState& state = State();
    const auto it = state.parents.find(view);
    if (it == state.parents.end() || it->second.empty() || it->second == view) return state.home;
    return it->second;
}

bool Views::Has(const std::string& view) {
    ViewsState& state = State();
    if (MarkerNamed(state.root, view)) return true;
    return state.registered.find(view) != state.registered.end();
}

void Views::Register(const std::string& view, const DirectX::XMFLOAT3& eye,
                     const DirectX::XMFLOAT3& target, const std::string& parent) {
    ViewsState& state = State();
    Placement placement;
    placement.position = eye;
    placement.rotation = EulerLookingAt(eye, target);
    state.registered[view] = placement;
    state.parents[view] = parent;
    Log::Info(L"[r5] vista registrada '" + Utf8ToWide(view) + L"'");
}

void Views::ClearRegistered() {
    State().registered.clear();
    State().parents.clear();
}

void Views::Dolly(const DirectX::XMFLOAT3& localOffset, float seconds, bool linear) {
    ViewsState& state = State();
    if (seconds <= 0.0f) return;
    state.dollyTarget = localOffset;
    state.dollyTime = seconds;
    state.dollyLinear = linear;
    state.dollyT = 0.0f;
}

void Views::StopDolly() {
    ViewsState& state = State();

    if (state.dollyTime > 0.0f && state.camera) {
        const float u = state.dollyT / state.dollyTime;
        const float k = state.dollyLinear ? u : EaseValue(Transition::Sine, Easing::InOut, u);
        DirectX::XMFLOAT3 right{1.0f, 0.0f, 0.0f}, up{0.0f, 1.0f, 0.0f}, forward{0.0f, 0.0f, 1.0f};
        CameraAxes(*state.camera, right, up, forward);
        const DirectX::XMFLOAT3& d = state.dollyTarget;
        state.base.position.x += (right.x * d.x + up.x * d.y + forward.x * d.z) * k;
        state.base.position.y += (right.y * d.x + up.y * d.y + forward.y * d.z) * k;
        state.base.position.z += (right.z * d.x + up.z * d.y + forward.z * d.z) * k;
    }
    state.dollyTarget = {0.0f, 0.0f, 0.0f};
    state.dollyTime = 0.0f;
    state.dollyT = 0.0f;
}

void Views::Shake(float amount, float seconds) {
    ViewsState& state = State();
    if (amount <= 0.0f || seconds <= 0.0f) return;

    state.shakeAmount = amount;
    state.shakeTime = seconds;
    state.shakeT = 0.0f;
    state.shakeStep = 0.0f;
}

void Views::Update(float deltaSeconds) {
    ViewsState& state = State();
    if (!state.camera || !state.hasBase) return;

    if (state.dollyTime > 0.0f) {
        state.dollyT = std::min(state.dollyT + deltaSeconds, state.dollyTime);
    }

    if (state.shakeAmount > 0.0f) {
        state.shakeT += deltaSeconds;
        if (state.shakeT >= state.shakeTime) {
            state.shakeAmount = 0.0f;
            state.shakeOffset = {0.0f, 0.0f, 0.0f};
        } else {

            state.shakeStep -= deltaSeconds;
            if (state.shakeStep <= 0.0f) {
                state.shakeStep = 0.03f;
                const float decay = 1.0f - state.shakeT / state.shakeTime;
                DirectX::XMFLOAT3 right{1.0f, 0.0f, 0.0f}, up{0.0f, 1.0f, 0.0f}, forward{0.0f, 0.0f, 1.0f};
                CameraAxes(*state.camera, right, up, forward);

                const float x = Signed01() * state.shakeAmount * decay;
                const float y = Signed01() * state.shakeAmount * decay;
                state.shakeOffset = {right.x * x + up.x * y, right.y * x + up.y * y,
                                     right.z * x + up.z * y};
            }
        }
    }

    Apply();
}

float Views::OffsetFromView() {
    ViewsState& state = State();
    if (!state.camera || !state.hasBase) return 0.0f;
    const float dx = state.camera->transform.position[0] - state.base.position.x;
    const float dy = state.camera->transform.position[1] - state.base.position.y;
    const float dz = state.camera->transform.position[2] - state.base.position.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

const std::string& Views::Current() { return State().current; }
const std::string& Views::Home() { return State().home; }
bool Views::AtHome() { return State().current == State().home; }

}

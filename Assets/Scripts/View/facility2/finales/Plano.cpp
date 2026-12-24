#include "Plano.h"

#include "../../../Services/MeshPoints.h"
#include "../../../Services/Views.h"

#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/UI/UiService.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace strace;
using namespace DirectX;

namespace anomaly::plano
{

namespace
{

struct Pose
{
    XMFLOAT3 eye{};
    XMFLOAT3 forward{0.0f, 0.0f, 1.0f};
    float fov = 50.0f;
    float roll = 0.0f;
};

struct State
{
    bool open = false;
    GameObject* camera = nullptr;
    float savedFov = 50.0f;
    std::string view;
    Pose home;
    Pose from;
    Pose now;
    Pose goal;
    float time = 0.0f;
    float length = 0.0f;
    Move move = Move::Steady;
    float clock = 0.0f;
    float sway = 0.0f;
    float tilt = 0.0f;
    float lookX = 0.0f;
    float lookY = 0.0f;
    float wantX = 0.0f;
    float wantY = 0.0f;
    float kick = 0.0f;
};

State g_plane;

Pose Read(const GameObject& shot)
{
    const XMMATRIX world = ComputeWorldMatrix(shot);
    Pose pose;
    XMStoreFloat3(&pose.eye, world.r[3]);
    XMStoreFloat3(&pose.forward, XMVector3Normalize(world.r[2]));
    pose.fov = shot.camera ? shot.camera->fovYDegrees : 50.0f;
    pose.roll = shot.transform.rotation[2];
    return pose;
}

Pose Blend(const Pose& a, const Pose& b, float t)
{
    Pose pose;
    XMStoreFloat3(&pose.eye, XMVectorLerp(XMLoadFloat3(&a.eye), XMLoadFloat3(&b.eye), t));
    XMVECTOR forward = XMVectorLerp(XMLoadFloat3(&a.forward), XMLoadFloat3(&b.forward), t);

    if (XMVectorGetX(XMVector3Length(forward)) < 0.05f)
    {
        forward = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
    }

    XMStoreFloat3(&pose.forward, XMVector3Normalize(forward));
    pose.fov = a.fov + (b.fov - a.fov) * t;
    pose.roll = a.roll + (b.roll - a.roll) * t;
    return pose;
}

}

void Open()
{
    if (g_plane.open)
    {
        return;
    }

    g_plane = State{};
    g_plane.camera = FindActiveCamera(SceneService::MutableRoots());

    if (!g_plane.camera || !g_plane.camera->camera)
    {
        return;
    }

    g_plane.savedFov = g_plane.camera->camera->fovYDegrees;
    g_plane.view = Views::Current();
    g_plane.now = Read(*g_plane.camera);
    g_plane.goal = g_plane.now;
    g_plane.home = g_plane.now;
    g_plane.open = true;
}

void Close()
{
    if (!g_plane.open)
    {
        return;
    }

    const XMFLOAT3& eye = g_plane.home.eye;
    const XMFLOAT3& forward = g_plane.home.forward;
    Views::Pose(eye, {eye.x + forward.x, eye.y + forward.y, eye.z + forward.z}, 0.0f);
    g_plane.camera->camera->fovYDegrees = g_plane.savedFov;
    const std::string view = g_plane.view;
    g_plane = State{};

    if (Views::Has(view))
    {
        Views::GoTo(view);
    }
}

void Update(float deltaSeconds)
{
    if (!g_plane.open)
    {
        return;
    }

    g_plane.clock += deltaSeconds;
    g_plane.time = std::min(g_plane.length, g_plane.time + deltaSeconds);
    const float along = g_plane.length > 0.0f ? g_plane.time / g_plane.length : 1.0f;
    const float left = 1.0f - along;
    const float t = g_plane.move == Move::Steady ? along : 1.0f - left * left * left;
    g_plane.now = Blend(g_plane.from, g_plane.goal, t);
    const float ease = 1.0f - std::exp(-3.0f * deltaSeconds);
    g_plane.lookX += (g_plane.wantX - g_plane.lookX) * ease;
    g_plane.lookY += (g_plane.wantY - g_plane.lookY) * ease;
    g_plane.kick *= std::exp(-6.0f * deltaSeconds);

    const XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    XMVECTOR forward = XMLoadFloat3(&g_plane.now.forward);
    const XMVECTOR right = XMVector3Normalize(XMVector3Cross(up, forward));
    const XMVECTOR over = XMVector3Cross(forward, right);
    const float time = g_plane.clock;
    const float drift = g_plane.sway * (0.6f * std::sin(time * 0.53f) + 0.4f * std::sin(time * 0.91f));
    const float rise = g_plane.sway * (0.6f * std::sin(time * 0.41f + 1.3f) + 0.4f * std::sin(time * 0.77f));
    XMVECTOR eye = XMLoadFloat3(&g_plane.now.eye);
    eye = XMVectorAdd(eye, XMVectorScale(right, drift));
    eye = XMVectorAdd(eye, XMVectorScale(over, rise));
    forward = XMVectorAdd(forward, XMVectorScale(right, g_plane.lookX));
    forward = XMVectorAdd(forward, XMVectorScale(over, g_plane.lookY));

    XMFLOAT3 eyePoint{};
    XMFLOAT3 target{};
    XMStoreFloat3(&eyePoint, eye);
    XMStoreFloat3(&target, XMVectorAdd(eye, XMVector3Normalize(forward)));
    const float roll = g_plane.now.roll + g_plane.tilt * std::sin(time * 0.37f);
    Views::Pose(eyePoint, target, roll);
    g_plane.camera->camera->fovYDegrees = g_plane.now.fov - g_plane.kick;
}

void Cut(const GameObject* shot)
{
    if (!g_plane.open || !shot)
    {
        return;
    }

    g_plane.goal = Read(*shot);
    g_plane.from = g_plane.goal;
    g_plane.now = g_plane.goal;
    g_plane.length = 0.0f;
    g_plane.time = 0.0f;
    g_plane.lookX = 0.0f;
    g_plane.lookY = 0.0f;
}

void Travel(const GameObject* shot, float seconds, Move move)
{
    if (!g_plane.open || !shot)
    {
        return;
    }

    g_plane.from = g_plane.now;
    g_plane.goal = Read(*shot);
    g_plane.length = std::max(0.01f, seconds);
    g_plane.move = move;
    g_plane.time = 0.0f;
}

void Breathe(float metres, float degrees)
{
    g_plane.sway = metres;
    g_plane.tilt = degrees;
}

void Follow(float x, float y)
{
    g_plane.wantX = x;
    g_plane.wantY = y;
}

void Kick(float degrees)
{
    g_plane.kick = std::max(g_plane.kick, degrees);
}

bool IsOpen()
{
    return g_plane.open;
}

bool Moving()
{
    return g_plane.open && g_plane.time < g_plane.length;
}

bool Project(const XMFLOAT3& point, float& x, float& y)
{
    const GameObject* camera = FindActiveCamera(SceneService::Roots());

    if (!camera || !camera->camera)
    {
        return false;
    }

    const float width = UiService::Width();
    const float height = UiService::Height();
    const XMMATRIX view = ComputeGameCameraView(*camera);
    const XMMATRIX lens = ComputeGameCameraProjection(*camera->camera, ProjectType::Project3D, width / height);
    XMFLOAT2 screen{};

    if (!WorldToScreen(view * lens, point, width, height, screen))
    {
        return false;
    }

    x = screen.x;
    y = screen.y;
    return true;
}

}

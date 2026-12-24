#include "Ruina.h"

#include "Polvo.h"
#include "Techos.h"

#include "../../../Services/MeshPoints.h"

#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

using namespace strace;
using namespace DirectX;

namespace anomaly::ruina
{

namespace
{

constexpr int kChunks = 170;
constexpr float kGravity = -7.5f;
constexpr float kRoomGravity = -4.9f;

struct Piece
{
    GameObject* node = nullptr;
    std::string group;
    XMFLOAT3 center{};
    XMFLOAT3 restPosition{};
    XMFLOAT3 restRotation{};
    XMFLOAT3 moved{};
    XMFLOAT3 speed{};
    XMFLOAT3 spin{};
    XMFLOAT3 turned{};
    XMFLOAT4X4 toParent{};
    float drag = 0.10f;
    bool flying = false;
};

struct Lean
{
    GameObject* node = nullptr;
    XMFLOAT3 rest{};
    XMFLOAT3 goal{};
    float time = 0.0f;
    float length = 1.0f;
};

struct Chunk
{
    GameObject* node = nullptr;
    XMFLOAT3 speed{};
    XMFLOAT3 spin{};
    float half = 0.0f;
    float life = 0.0f;
};

std::vector<Piece> g_pieces;
std::vector<Lean> g_leans;
std::vector<Chunk> g_chunks;
std::vector<const GameObject*> g_shapes;
std::mt19937 g_random{20261225};
size_t g_next = 0;
float g_scale = 1.0f;

float Between(float low, float high)
{
    return std::uniform_real_distribution<float>(low, high)(g_random);
}

XMFLOAT3 AnyWay()
{
    const float height = Between(-1.0f, 1.0f);
    const float turn = Between(0.0f, 6.2831853f);
    const float flat = std::sqrt(std::max(0.0f, 1.0f - height * height));
    return {flat * std::cos(turn), height, flat * std::sin(turn)};
}

void CollectFrom(GameObject& node, const std::string& group)
{
    if (!node.meshPath.empty())
    {
        XMFLOAT3 low{};
        XMFLOAT3 high{};

        if (SubtreeBoundsWorld(node, low, high))
        {
            Piece piece;
            piece.node = &node;
            piece.group = group;
            piece.center = {(low.x + high.x) * 0.5f, (low.y + high.y) * 0.5f, (low.z + high.z) * 0.5f};
            g_pieces.push_back(piece);
        }

        return;
    }

    for (const auto& child : node.children)
    {
        if (child)
        {
            CollectFrom(*child, group);
        }
    }
}

bool IsMouth(const Piece& piece)
{
    const std::string& name = piece.node->name;
    const bool core = name.find(".Punta") != std::string::npos || name.find(".Rotor") != std::string::npos || name.find(".Mastil") != std::string::npos;
    return core || name.find(".Tubo") != std::string::npos || name.find(".Helice") != std::string::npos;
}

void Release(Piece& piece)
{
    const float* position = piece.node->transform.position;
    const float* rotation = piece.node->transform.rotation;
    piece.restPosition = {position[0], position[1], position[2]};
    piece.restRotation = {rotation[0], rotation[1], rotation[2]};
    XMMATRIX parent = XMMatrixIdentity();

    if (piece.node->parent)
    {
        parent = ComputeWorldMatrix(*piece.node->parent);
        parent.r[3] = XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f);
    }

    XMStoreFloat4x4(&piece.toParent, XMMatrixInverse(nullptr, parent));
    piece.moved = {};
    piece.turned = {};
    piece.flying = true;
}

Chunk& NextChunk()
{
    if (g_chunks.size() < static_cast<size_t>(kChunks))
    {
        auto node = std::make_unique<GameObject>();
        node->name = "Escombro";
        node->primitive = PrimitiveType::Empty;
        node->castShadows = false;
        auto& roots = SceneService::MutableRoots();
        roots.push_back(std::move(node));
        Chunk chunk;
        chunk.node = roots.back().get();
        g_chunks.push_back(chunk);
        return g_chunks.back();
    }

    g_next = (g_next + 1) % g_chunks.size();
    return g_chunks[g_next];
}

void Throw(const XMFLOAT3& at, const XMFLOAT3& speed, float size, float life)
{
    Chunk& chunk = NextChunk();
    float* position = chunk.node->transform.position;
    float* scale = chunk.node->transform.scale;
    position[0] = at.x;
    position[1] = at.y;
    position[2] = at.z;
    const float whole = size * Between(0.35f, 1.15f);
    scale[0] = whole * Between(0.8f, 1.2f);
    scale[1] = whole * Between(0.7f, 1.0f);
    scale[2] = whole * Between(0.8f, 1.2f);

    if (!g_shapes.empty())
    {
        const GameObject& shape = *g_shapes[g_random() % g_shapes.size()];
        chunk.node->meshPath = shape.meshPath;
        chunk.node->submeshMaterials = shape.submeshMaterials;
    }

    chunk.half = whole * 0.2f;
    chunk.speed = speed;
    chunk.spin = {Between(-320.0f, 320.0f), Between(-320.0f, 320.0f), Between(-320.0f, 320.0f)};
    chunk.life = life;
    chunk.node->active = true;
}

}

void Arm()
{
    if (!g_pieces.empty())
    {
        return;
    }

    GameObject* machine = FindByPath(SceneService::MutableRoots(), "Maquina");

    if (!machine)
    {
        return;
    }

    for (const auto& group : machine->children)
    {
        if (group)
        {
            CollectFrom(*group, group->name);
        }
    }

    if (GameObject* shapes = FindByPath(SceneService::MutableRoots(), "Escombros"))
    {
        for (const auto& shape : shapes->children)
        {
            g_shapes.push_back(shape.get());
        }
    }

    techos::Arm();
    polvo::Arm();
}

void Forget()
{
    g_pieces.clear();
    g_leans.clear();
    g_chunks.clear();
    g_shapes.clear();
    techos::Forget();
    polvo::Forget();
    g_next = 0;
    g_scale = 1.0f;
}

void Update(float deltaSeconds)
{
    const float step = deltaSeconds * g_scale;
    techos::Update(deltaSeconds);
    polvo::Update(deltaSeconds);

    for (Lean& lean : g_leans)
    {
        lean.time = std::min(lean.length, lean.time + step);
        const float along = lean.time / lean.length;
        const float fall = along * along;
        float* rotation = lean.node->transform.rotation;
        rotation[0] = lean.rest.x + lean.goal.x * fall;
        rotation[1] = lean.rest.y + lean.goal.y * fall;
        rotation[2] = lean.rest.z + lean.goal.z * fall;
    }

    for (Piece& piece : g_pieces)
    {
        if (!piece.flying)
        {
            continue;
        }

        const float hold = std::exp(-piece.drag * step);
        piece.speed.x *= hold;
        piece.speed.y = piece.speed.y * hold + kGravity * step;
        piece.speed.z *= hold;
        piece.moved.x += piece.speed.x * step;
        piece.moved.y += piece.speed.y * step;
        piece.moved.z += piece.speed.z * step;
        piece.turned.x += piece.spin.x * step;
        piece.turned.y += piece.spin.y * step;
        piece.turned.z += piece.spin.z * step;

        XMFLOAT3 local{};
        XMStoreFloat3(&local, XMVector3TransformNormal(XMLoadFloat3(&piece.moved), XMLoadFloat4x4(&piece.toParent)));
        float* position = piece.node->transform.position;
        float* rotation = piece.node->transform.rotation;
        position[0] = piece.restPosition.x + local.x;
        position[1] = piece.restPosition.y + local.y;
        position[2] = piece.restPosition.z + local.z;
        rotation[0] = piece.restRotation.x + piece.turned.x;
        rotation[1] = piece.restRotation.y + piece.turned.y;
        rotation[2] = piece.restRotation.z + piece.turned.z;
    }

    for (Chunk& chunk : g_chunks)
    {
        if (chunk.life <= 0.0f)
        {
            continue;
        }

        chunk.life -= step;
        float* position = chunk.node->transform.position;
        float* rotation = chunk.node->transform.rotation;
        const float ground = techos::Ground(position[0], position[1] + 0.10f, position[2]) + chunk.half;
        chunk.speed.y += (ground > -10.0f ? kRoomGravity : kGravity) * step;
        position[0] += chunk.speed.x * step;
        position[1] += chunk.speed.y * step;
        position[2] += chunk.speed.z * step;
        rotation[0] += chunk.spin.x * step;
        rotation[1] += chunk.spin.y * step;
        rotation[2] += chunk.spin.z * step;

        if (position[1] < ground)
        {
            position[1] = ground;
            chunk.speed = {chunk.speed.x * 0.25f, 0.0f, chunk.speed.z * 0.25f};
            chunk.spin = {chunk.spin.x * 0.2f, chunk.spin.y * 0.2f, chunk.spin.z * 0.2f};
            chunk.life = std::max(chunk.life, 1.0f);
        }

        if (chunk.life <= 0.0f)
        {
            chunk.node->active = false;
        }
    }
}

void Blow(const std::string& group, const XMFLOAT3& from, float force, float share)
{
    for (Piece& piece : g_pieces)
    {
        if (piece.flying || piece.group.rfind(group, 0) != 0 || IsMouth(piece) || Between(0.0f, 1.0f) > share)
        {
            continue;
        }

        const XMFLOAT3 way{piece.center.x - from.x, piece.center.y - from.y, piece.center.z - from.z};
        const float distance = std::max(1.0f, std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z));
        const float push = force * Between(0.55f, 1.35f) / (1.0f + 0.03f * distance);
        const XMFLOAT3 stray = AnyWay();
        Release(piece);
        piece.speed.x = push * (way.x / distance + 0.55f * stray.x);
        piece.speed.y = push * (way.y / distance + 0.55f * stray.y) + 0.25f * force;
        piece.speed.z = push * (way.z / distance + 0.55f * stray.z);
        piece.spin = {Between(-50.0f, 50.0f), Between(-50.0f, 50.0f), Between(-50.0f, 50.0f)};
    }
}

void Tilt(const std::string& group, const XMFLOAT3& degrees, float seconds)
{
    GameObject* node = FindByPath(SceneService::MutableRoots(), ("Maquina/" + group).c_str());

    if (!node)
    {
        return;
    }

    Lean lean;
    lean.node = node;
    lean.rest = {node->transform.rotation[0], node->transform.rotation[1], node->transform.rotation[2]};
    lean.goal = degrees;
    lean.length = std::max(0.05f, seconds);
    g_leans.push_back(lean);
}

void Debris(const XMFLOAT3& from, int count, float force, float size)
{
    for (int i = 0; i < count; ++i)
    {
        const XMFLOAT3 way = AnyWay();
        const float push = force * Between(0.3f, 1.2f);
        const XMFLOAT3 at{from.x + way.x, from.y + way.y, from.z + way.z};
        Throw(at, {way.x * push, way.y * push + 0.3f * force, way.z * push}, size * Between(0.4f, 1.4f), Between(3.0f, 6.0f));
    }
}

void Rain(const XMFLOAT3& low, const XMFLOAT3& high, int count, float size)
{
    for (int i = 0; i < count; ++i)
    {
        const XMFLOAT3 at{Between(low.x, high.x), Between(low.y, high.y), Between(low.z, high.z)};
        Throw(at, {Between(-0.4f, 0.4f), Between(-1.0f, 0.0f), Between(-0.4f, 0.4f)}, size * Between(0.4f, 1.3f), Between(1.2f, 3.0f));
    }
}

void Slow(float scale)
{
    g_scale = std::max(0.0f, scale);
}

int Flying()
{
    int total = 0;

    for (const Piece& piece : g_pieces)
    {
        if (piece.flying)
        {
            ++total;
        }
    }

    return total;
}

}

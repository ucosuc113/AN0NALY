#include "Pared.h"

#include "../Glow.h"

#include "../../../Services/Settings.h"

#include "Engine/Rendering/Material.h"
#include "Engine/Rendering/MaterialCache.h"
#include "Engine/Scene/SceneService.h"

#include <DirectXMath.h>

using namespace strace;
using DirectX::XMFLOAT4;

namespace anomaly::pared
{

namespace
{

constexpr float kDominoes = 2.0f;
constexpr float kLung = 3.0f;
constexpr float kBoard = 4.0f;
constexpr float kAsleep = 100.0f;

struct Wave
{
    float fromX = 0.0f;
    float age = kAsleep;
};

struct State
{
    float mode = 0.0f;
    float level = 1.0f;
    float time = 0.0f;
    XMFLOAT4 first{};
    XMFLOAT4 second{};
    XMFLOAT4 third{};
    std::array<Wave, 2> waves{};
    size_t next = 0;
};

State g_wall;

void Choose(float mode, float level)
{
    g_wall.mode = mode;
    g_wall.level = level;
}

}

void Show(const Dominoes& look)
{
    Choose(kDominoes, look.level);
    g_wall.second = {look.fall, 0.0f, 0.0f, 0.0f};
}

void Show(const Lung& look)
{
    Choose(kLung, look.level);
    g_wall.first = {look.own, look.guide, look.match, look.faint};
    g_wall.second = {look.death, look.guideLight, 0.0f, 0.0f};
}

void Show(const Board& look)
{
    Choose(kBoard, look.level);
    g_wall.first = {look.sides[0], look.sides[1], look.sides[2], look.sides[3]};
    g_wall.second = {look.trap, look.power, look.wanted, look.centerX};
    g_wall.third = {look.closing, 0.0f, 0.0f, 0.0f};
}

void Push(float fromX)
{
    g_wall.waves[g_wall.next] = {fromX, 0.0f};
    g_wall.next = (g_wall.next + 1) % g_wall.waves.size();
}

void Release()
{
    g_wall = State{};
}

void Update(float deltaSeconds)
{
    if (g_wall.mode <= 0.0f)
    {
        return;
    }

    g_wall.time += deltaSeconds;

    for (Wave& wave : g_wall.waves)
    {
        wave.age += deltaSeconds;
    }

    MaterialCache* materials = SceneService::Materials();
    Material* wall = materials ? materials->GetMutable(glow::HexMaterial()) : nullptr;

    if (!wall)
    {
        return;
    }

    if (g_wall.mode == kDominoes)
    {
        const Wave& a = g_wall.waves[0];
        const Wave& b = g_wall.waves[1];
        g_wall.first = {a.fromX, a.age, b.fromX, b.age};
    }

    const float calm = Settings::ReduceFlashing() ? 0.35f : 1.0f;
    wall->userParams[1] = {g_wall.mode, g_wall.level, calm, g_wall.time};
    wall->userParams[2] = g_wall.first;
    wall->userParams[3] = g_wall.second;
    wall->userParams[4] = g_wall.third;
    wall->emissiveColor = {1.0f, 1.0f, 1.0f};
}

}

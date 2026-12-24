#include "Polvo.h"

#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

using namespace strace;
using namespace DirectX;

namespace anomaly::polvo
{

namespace
{

constexpr int kClouds = 72;
constexpr int kLevels = 10;
constexpr int kShapes = 4;

struct Cloud
{
    GameObject* node = nullptr;
    XMFLOAT3 speed{};
    float size = 0.0f;
    float strength = 0.0f;
    float roll = 0.0f;
    float turn = 0.0f;
    float age = 0.0f;
    float life = 0.0f;
    int level = -1;
};

std::vector<Cloud> g_clouds;
std::vector<std::wstring> g_levels;
std::mt19937 g_random{77};
size_t g_next = 0;

float Between(float low, float high)
{
    return std::uniform_real_distribution<float>(low, high)(g_random);
}

void Paint(Cloud& cloud, float alpha)
{
    const int level = std::clamp(static_cast<int>(alpha * kLevels), 0, kLevels - 1);

    if (level == cloud.level)
    {
        return;
    }

    cloud.level = level;
    cloud.node->materialPath = g_levels[level];
}

}

void Arm()
{
    if (!g_clouds.empty())
    {
        return;
    }

    for (int i = 1; i <= kLevels; ++i)
    {
        g_levels.push_back(L"Assets/Materials/mapa2/polvo_" + std::to_wstring(i) + L".strmat");
    }

    auto& roots = SceneService::MutableRoots();

    for (int i = 0; i < kClouds; ++i)
    {
        auto node = std::make_unique<GameObject>();
        node->name = "Nube de polvo";
        node->primitive = PrimitiveType::Empty;
        node->meshPath = L"Assets/Meshes/mapa2/polvo_" + std::to_wstring(i % kShapes) + L".strmesh";
        node->castShadows = false;
        node->faceCulling = false;
        node->active = false;
        roots.push_back(std::move(node));

        Cloud cloud;
        cloud.node = roots.back().get();
        g_clouds.push_back(cloud);
    }
}

void Forget()
{
    g_clouds.clear();
    g_levels.clear();
    g_next = 0;
}

void Clear()
{
    for (Cloud& cloud : g_clouds)
    {
        cloud.life = 0.0f;
        cloud.node->active = false;
    }
}

void Puff(const XMFLOAT3& at, float size, float strength, float life)
{
    if (g_clouds.empty())
    {
        return;
    }

    g_next = (g_next + 1) % g_clouds.size();
    Cloud& cloud = g_clouds[g_next];
    const float way = Between(0.0f, 6.2831853f);
    const float push = Between(0.15f, 0.7f) * size;
    cloud.speed = {push * std::cos(way), Between(0.05f, 0.28f), push * std::sin(way)};
    cloud.size = size * Between(0.8f, 1.25f);
    cloud.strength = strength;
    cloud.roll = Between(0.0f, 360.0f);
    cloud.turn = Between(-9.0f, 9.0f);
    cloud.age = 0.0f;
    cloud.life = life * Between(0.8f, 1.2f);
    cloud.node->transform.position[0] = at.x;
    cloud.node->transform.position[1] = at.y;
    cloud.node->transform.position[2] = at.z;
}

void Update(float deltaSeconds)
{
    const GameObject* camera = FindActiveCamera(SceneService::Roots());

    if (!camera)
    {
        return;
    }

    for (Cloud& cloud : g_clouds)
    {
        if (cloud.life <= 0.0f)
        {
            continue;
        }

        cloud.age += deltaSeconds;
        const float along = cloud.age / cloud.life;

        if (along >= 1.0f)
        {
            cloud.life = 0.0f;
            cloud.node->active = false;
            continue;
        }

        const float hold = std::exp(-1.5f * deltaSeconds);
        cloud.speed.x *= hold;
        cloud.speed.y *= hold;
        cloud.speed.z *= hold;

        float* position = cloud.node->transform.position;
        float* rotation = cloud.node->transform.rotation;
        float* scale = cloud.node->transform.scale;
        position[0] += cloud.speed.x * deltaSeconds;
        position[1] += cloud.speed.y * deltaSeconds;
        position[2] += cloud.speed.z * deltaSeconds;

        const float grown = 0.35f + 0.65f * (1.0f - std::exp(-2.2f * cloud.age));
        const float wide = cloud.size * grown * (1.0f + 0.35f * along);
        scale[0] = wide;
        scale[1] = wide;
        scale[2] = wide;
        rotation[0] = camera->transform.rotation[0];
        rotation[1] = camera->transform.rotation[1];
        rotation[2] = cloud.roll + cloud.turn * cloud.age;

        const float rise = std::min(1.0f, cloud.age / 0.12f);
        const float fade = (1.0f - along) * (1.0f - along);
        Paint(cloud, cloud.strength * rise * fade);
        cloud.node->active = true;
    }
}

}

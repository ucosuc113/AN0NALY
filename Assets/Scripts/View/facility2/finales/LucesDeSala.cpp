#include "LucesDeSala.h"

#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace strace;

namespace anomaly::luces
{

namespace
{

struct Bulb
{
    GameObject* node = nullptr;
    std::string room;
    DirectX::XMFLOAT3 color{};
    float order = 0.0f;
    float level = 1.0f;
    float levelGoal = 1.0f;
    float levelSpeed = 1.0f;
    DirectX::XMFLOAT3 tint{1.0f, 1.0f, 1.0f};
    float amount = 0.0f;
    float amountGoal = 0.0f;
    float amountSpeed = 1.0f;
    float flicker = 0.0f;
    bool filler = false;
};

std::vector<Bulb> g_bulbs;
float g_pulse = 0.0f;
float g_time = 0.0f;
int g_killed = 0;

float Approach(float now, float goal, float step)
{
    if (goal > now)
    {
        return std::min(goal, now + step);
    }

    return std::max(goal, now - step);
}

float Speed(float distance, float seconds)
{
    return seconds <= 0.0f ? 1000.0f : std::max(0.001f, std::fabs(distance) / seconds);
}

float Noise(float seed, float time)
{
    const float a = std::sin(time * 23.0f + seed * 7.1f);
    const float b = std::sin(time * 57.0f + seed * 3.7f);
    return 0.5f + 0.25f * a + 0.25f * b;
}

void SetLevel(Bulb& bulb, float level, float seconds)
{
    bulb.levelGoal = level;
    bulb.levelSpeed = Speed(level - bulb.level, seconds);
}

void SetTint(Bulb& bulb, const DirectX::XMFLOAT3& color, float amount, float seconds)
{
    bulb.tint = color;
    bulb.amountGoal = amount;
    bulb.amountSpeed = Speed(amount - bulb.amount, seconds);
}

}

void Collect()
{
    Forget();
    GameObject* root = FindByPath(SceneService::MutableRoots(), "Luces");

    if (!root)
    {
        return;
    }

    for (const auto& child : root->children)
    {
        if (!child || !child->light)
        {
            continue;
        }

        const std::string& name = child->name;

        if (name.rfind("Acel_", 0) == 0 || name.rfind("Camara_", 0) == 0)
        {
            continue;
        }

        size_t cut = name.find("_luz");
        const bool filler = cut == std::string::npos;

        if (filler)
        {
            cut = name.find("_relleno");
        }

        if (cut == std::string::npos)
        {
            continue;
        }

        Bulb bulb;
        bulb.node = child.get();
        bulb.room = name.substr(0, cut);
        bulb.color = child->light->color;
        bulb.order = child->transform.position[0] + 100.0f * child->transform.position[2];
        bulb.filler = filler;

        if (bulb.room == "Pasillo_Largo")
        {
            bulb.order = child->transform.position[0];
        }

        g_bulbs.push_back(bulb);
    }

    std::stable_sort(g_bulbs.begin(), g_bulbs.end(), [](const Bulb& a, const Bulb& b)
    {
        return a.order < b.order;
    });
}

void Forget()
{
    for (Bulb& bulb : g_bulbs)
    {
        bulb.node->light->color = bulb.color;
    }

    g_bulbs.clear();
    g_pulse = 0.0f;
    g_killed = 0;
}

void Update(float deltaSeconds)
{
    g_time += deltaSeconds;
    g_pulse *= std::exp(-5.0f * deltaSeconds);

    for (size_t i = 0; i < g_bulbs.size(); ++i)
    {
        Bulb& bulb = g_bulbs[i];
        bulb.level = Approach(bulb.level, bulb.levelGoal, bulb.levelSpeed * deltaSeconds);
        bulb.amount = Approach(bulb.amount, bulb.amountGoal, bulb.amountSpeed * deltaSeconds);

        float level = bulb.level * (1.0f + g_pulse);

        if (bulb.flicker > 0.0f)
        {
            const float drop = Noise(static_cast<float>(i), g_time) < 0.34f ? 1.0f : 0.0f;
            level *= 1.0f - bulb.flicker * drop;
        }

        LightComponent& light = *bulb.node->light;
        light.intensity *= level;
        light.color.x = bulb.color.x + (bulb.tint.x - bulb.color.x) * bulb.amount;
        light.color.y = bulb.color.y + (bulb.tint.y - bulb.color.y) * bulb.amount;
        light.color.z = bulb.color.z + (bulb.tint.z - bulb.color.z) * bulb.amount;
    }
}

void Level(const std::string& room, float level, float seconds)
{
    for (Bulb& bulb : g_bulbs)
    {
        if (bulb.room == room)
        {
            SetLevel(bulb, level, seconds);
        }
    }
}

void LevelAll(float level, float seconds)
{
    for (Bulb& bulb : g_bulbs)
    {
        SetLevel(bulb, level, seconds);
    }
}

void Tint(const std::string& room, const DirectX::XMFLOAT3& color, float amount, float seconds)
{
    for (Bulb& bulb : g_bulbs)
    {
        if (bulb.room == room)
        {
            SetTint(bulb, color, amount, seconds);
        }
    }
}

void TintAll(const DirectX::XMFLOAT3& color, float amount, float seconds)
{
    for (Bulb& bulb : g_bulbs)
    {
        SetTint(bulb, color, amount, seconds);
    }
}

void Pulse(float amount)
{
    g_pulse = std::max(g_pulse, amount);
}

void Flicker(const std::string& room, float amount)
{
    for (Bulb& bulb : g_bulbs)
    {
        if (room.empty() || bulb.room == room)
        {
            bulb.flicker = amount;
        }
    }
}

int Count(const std::string& room)
{
    int total = 0;

    for (const Bulb& bulb : g_bulbs)
    {
        if (bulb.room == room && !bulb.filler)
        {
            ++total;
        }
    }

    return total;
}

void Lamp(const std::string& room, int index, float level, float seconds)
{
    int lamp = 0;
    int filler = 0;

    for (Bulb& bulb : g_bulbs)
    {
        if (bulb.room != room)
        {
            continue;
        }

        int& counter = bulb.filler ? filler : lamp;

        if (counter == index)
        {
            SetLevel(bulb, level, seconds);
        }

        ++counter;
    }
}

void Kill(int count)
{
    for (int i = 0; i < count && g_killed < static_cast<int>(g_bulbs.size()); ++i)
    {
        const size_t pick = (static_cast<size_t>(g_killed) * 29 + 7) % g_bulbs.size();
        SetLevel(g_bulbs[pick], 0.0f, 0.12f);
        ++g_killed;
    }
}

void Restore(float seconds)
{
    g_killed = 0;

    for (Bulb& bulb : g_bulbs)
    {
        SetLevel(bulb, 1.0f, seconds);
        SetTint(bulb, bulb.tint, 0.0f, seconds);
        bulb.flicker = 0.0f;
    }
}

}
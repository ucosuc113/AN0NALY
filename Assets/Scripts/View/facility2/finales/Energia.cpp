#include "Energia.h"

#include "../../../Services/Sfx.h"

#include "Engine/Rendering/MaterialCache.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"

#include <DirectXMath.h>

#include <array>
#include <string>
#include <vector>

using namespace strace;
using DirectX::XMFLOAT3;

namespace anomaly::energia
{

namespace
{

struct Step
{
    float until;
    float level;
};

struct Glow
{
    std::wstring path;
    XMFLOAT3 color{};
};

constexpr std::array<Step, 5> kStumble =
{{
    {0.16f, 0.25f},
    {0.52f, 0.85f},
    {0.70f, 0.12f},
    {1.05f, 0.50f},
    {1.16f, 0.08f}
}};

const std::array<const wchar_t*, 9> kPowered =
{
    L"led_violeta",
    L"led_ambar",
    L"led_verde",
    L"led_rojo",
    L"lum_frio",
    L"lum_calida",
    L"refri",
    L"tubo_luz",
    L"nucleo"
};

std::vector<Glow> g_glows;
GameObject* g_screens = nullptr;
float g_time = -1.0f;
float g_level = 1.0f;
bool g_inside = false;

void Shine(float level)
{
    MaterialCache* materials = SceneService::Materials();

    if (!materials)
    {
        return;
    }

    for (const Glow& glow : g_glows)
    {
        if (Material* material = materials->GetMutable(glow.path))
        {
            material->emissiveColor = {glow.color.x * level, glow.color.y * level, glow.color.z * level};
        }
    }
}

void Remember()
{
    MaterialCache* materials = SceneService::Materials();

    if (!materials || !g_glows.empty())
    {
        return;
    }

    for (const wchar_t* name : kPowered)
    {
        Glow glow;
        glow.path = L"Assets/Materials/mapa2/" + std::wstring(name) + L".strmat";

        if (const Material* material = materials->GetMutable(glow.path))
        {
            glow.color = material->emissiveColor;
            g_glows.push_back(glow);
        }
    }
}

float LevelAt(float time)
{
    for (const Step& step : kStumble)
    {
        if (time < step.until)
        {
            return step.level;
        }
    }

    return 0.0f;
}

void DimLamps(bool machine, float level)
{
    GameObject* lamps = FindByPath(SceneService::MutableRoots(), "Luces");

    if (!lamps)
    {
        return;
    }

    for (const auto& lamp : lamps->children)
    {
        if (!lamp || !lamp->light)
        {
            continue;
        }

        const bool outside = lamp->name.rfind("Acel_", 0) == 0 || lamp->name.rfind("Camara_", 0) == 0;

        if (outside == machine)
        {
            lamp->light->intensity *= level;
        }
    }
}

}

void Forget()
{
    Shine(1.0f);
    g_glows.clear();

    if (g_screens)
    {
        g_screens->active = true;
    }

    g_screens = nullptr;
    g_time = -1.0f;
    g_level = 1.0f;
    g_inside = false;
}

void Indoors(bool inside)
{
    g_inside = inside;
}

void Cut()
{
    if (g_time >= 0.0f)
    {
        return;
    }

    Remember();
    g_screens = FindByPath(SceneService::MutableRoots(), "Pantallas");
    g_time = 0.0f;
    Sfx::Play("breaker_off", -1.0f);
}

bool IsCut()
{
    return g_time >= 0.0f;
}

void Update(float deltaSeconds)
{
    if (g_inside)
    {
        DimLamps(true, 0.0f);
    }

    if (g_time < 0.0f)
    {
        return;
    }

    g_time += deltaSeconds;
    g_level = LevelAt(g_time);
    Shine(g_level);
    DimLamps(false, g_level);

    if (g_screens)
    {
        g_screens->active = g_level > 0.4f;
    }
}

}

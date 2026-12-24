#include "Lente.h"

#include "../../../Services/Settings.h"

#include "Engine/Components/Rendering/SubViewport.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Rendering/Material.h"
#include "Engine/Rendering/MaterialCache.h"
#include "Engine/Scene/ComponentQuery.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"

#include <algorithm>
#include <cmath>

using namespace strace;

namespace anomaly::lente
{

namespace
{

constexpr const wchar_t* kLensMaterial = L"Assets/Materials/Orb.strmat";

struct State
{
    bool open = false;
    GameObject* camera = nullptr;
    SubViewport* screen = nullptr;
    SubViewport savedScreen;
    ColorGrading savedGrade;
    float savedAperture = 0.0f;
    float savedFocus = 5.0f;
    Look from;
    Look now;
    Look goal;
    float time = 0.0f;
    float length = 1.0f;
    float warp = 0.0f;
    float flash = 0.0f;
    float x = 0.5f;
    float y = 0.5f;
};

State g_lens;

float Mix(float a, float b, float t)
{
    return a + (b - a) * t;
}

Material* LensMaterial()
{
    MaterialCache* materials = SceneService::Materials();
    return materials ? materials->GetMutable(kLensMaterial) : nullptr;
}

void Apply()
{
    const Look& look = g_lens.now;

    if (g_lens.camera && g_lens.camera->camera)
    {
        ColorGrading grade = g_lens.savedGrade;
        grade.enabled = true;
        grade.exposure += look.exposure;
        grade.contrast *= look.contrast;
        grade.saturation *= look.saturation;
        grade.temperature += look.temperature;
        g_lens.camera->camera->grade = grade;
        g_lens.camera->camera->aperture = look.blur;
        g_lens.camera->camera->focusDistance = std::max(0.1f, look.focus);
    }

    if (g_lens.screen)
    {
        g_lens.screen->bloom = true;
        g_lens.screen->bloomThreshold = 0.78f;
        g_lens.screen->bloomRadius = 1.4f;
        g_lens.screen->bloomIntensity = look.bloom + 0.8f * g_lens.flash;
    }

    if (Material* lens = LensMaterial())
    {
        const float calm = Settings::ReduceFlashing() ? 0.35f : 1.0f;
        lens->userParams[4] = {99.0f, 0.0f, 0.0f, 0.0f};
        lens->userParams[5].w = look.warp + g_lens.warp * calm;
        lens->userParams[7] = {0.0f, g_lens.x, g_lens.y, g_lens.flash * calm};
    }
}

}

void Open()
{
    if (g_lens.open)
    {
        return;
    }

    g_lens = State{};
    g_lens.camera = FindActiveCamera(SceneService::MutableRoots());

    if (g_lens.camera && g_lens.camera->camera)
    {
        g_lens.savedGrade = g_lens.camera->camera->grade;
        g_lens.savedAperture = g_lens.camera->camera->aperture;
        g_lens.savedFocus = g_lens.camera->camera->focusDistance;
    }

    if (GameObject* node = FindByPath(SceneService::MutableRoots(), "PixelViewport"))
    {
        g_lens.screen = GetComponent<SubViewport>(*node);

        if (g_lens.screen)
        {
            g_lens.savedScreen = *g_lens.screen;
        }
    }

    g_lens.open = true;
}

void Close()
{
    if (!g_lens.open)
    {
        return;
    }

    if (g_lens.camera && g_lens.camera->camera)
    {
        g_lens.camera->camera->grade = g_lens.savedGrade;
        g_lens.camera->camera->aperture = g_lens.savedAperture;
        g_lens.camera->camera->focusDistance = g_lens.savedFocus;
    }

    if (g_lens.screen)
    {
        *g_lens.screen = g_lens.savedScreen;
    }

    if (Material* lens = LensMaterial())
    {
        lens->userParams[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        lens->userParams[5] = {0.0f, 0.0f, 0.0f, 0.0f};
        lens->userParams[7] = {0.0f, 0.0f, 0.0f, 0.0f};
    }

    g_lens = State{};
}

void Update(float deltaSeconds)
{
    if (!g_lens.open)
    {
        return;
    }

    g_lens.time = std::min(g_lens.length, g_lens.time + deltaSeconds);
    const float along = g_lens.length > 0.0f ? g_lens.time / g_lens.length : 1.0f;
    const float t = along * along * (3.0f - 2.0f * along);
    const Look& a = g_lens.from;
    const Look& b = g_lens.goal;
    g_lens.now.exposure = Mix(a.exposure, b.exposure, t);
    g_lens.now.contrast = Mix(a.contrast, b.contrast, t);
    g_lens.now.saturation = Mix(a.saturation, b.saturation, t);
    g_lens.now.temperature = Mix(a.temperature, b.temperature, t);
    g_lens.now.bloom = Mix(a.bloom, b.bloom, t);
    g_lens.now.warp = Mix(a.warp, b.warp, t);
    g_lens.now.focus = Mix(a.focus, b.focus, t);
    g_lens.now.blur = Mix(a.blur, b.blur, t);
    g_lens.warp *= std::exp(-3.6f * deltaSeconds);
    g_lens.flash *= std::exp(-4.5f * deltaSeconds);
    Apply();
}

void Go(const Look& look, float seconds)
{
    g_lens.from = g_lens.now;
    g_lens.goal = look;
    g_lens.time = 0.0f;
    g_lens.length = std::max(0.001f, seconds);
}

void Punch(float warp, float flash)
{
    g_lens.warp = std::max(g_lens.warp, warp);
    g_lens.flash = std::max(g_lens.flash, flash);
}

void Center(float x, float y)
{
    g_lens.x = std::clamp(x, -0.5f, 1.5f);
    g_lens.y = std::clamp(y, -0.5f, 1.5f);
}

bool IsOpen()
{
    return g_lens.open;
}

}
#include "Mapa2.h"
#include "FocusNav.h"
#include "Fase1.h"

#include "../../Services/Accent.h"

#include "../../Services/GameFlow.h"
#include "../../Services/SplitView.h"
#include "../../Services/HudOverlays.h"
#include "../../Services/Pointer.h"
#include "../../Services/ScreenFlash.h"
#include "../../Services/Settings.h"
#include "../../Services/Sfx.h"
#include "../../Services/ViewTravel.h"
#include "../../Services/Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/GameTime.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Input/InputService.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"

#include <cmath>
#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;

namespace {

constexpr float kDarkHold = 0.8f;
constexpr int kWarmFrames = 4;
constexpr float kHumDb = -16.0f;
constexpr float kRoomLight = 1.0f;

const wchar_t* const kOff = L"Assets/Materials/mapa2/apagado.strmat";
const wchar_t* const kGlow[] = {L"panel_luz", L"led_violeta", L"led_ambar", L"led_verde", L"nucleo"};

struct Fixture {
    GameObject* node;
    float intensity;
    bool fill;
};

}

class Instalacion2 : public IScript {
public:
    void OnStart() override {
        GameFlow::Set(GameFlow::Stage::Entering);
        ScreenFlash::Set({0.0f, 0.0f, 0.0f}, 1.0f);
        Sfx::Install();
        Settings::Install();
        mapa2::Reset();
        accent::UseBlue();
        m_focusRoot = nullptr;

        InputActions& input = InputService::Actions();
        input.BindMouseButton("pointer_click", MouseButton::Left);
        input.BindKey("view_back", Key::Backspace);
        input.BindKey("view_back", Key::Space);
        input.BindKey("map_toggle", Key::Space);
        input.BindKey("view_prev", Key::A);
        input.BindKey("view_prev", Key::Left);
        input.BindKey("view_next", Key::D);
        input.BindKey("view_next", Key::Right);

        GameObject* camera = FindActiveCamera(SceneService::MutableRoots());
        if (!camera) {
            Log::Error(L"[i2] no hay camara activa");
            return;
        }
        Views::ClearRegistered();
        for (const mapa2::Spot& spot : mapa2::kSpots) Views::Register(spot.id, spot.eye, spot.target);
        for (const mapa2::Spot& spot : mapa2::kViews) Views::Register(spot.id, spot.eye, spot.target);
        Views::SetContext(camera, gameObject);
        focusnav::InstallStrips();

        CutPower();
        fase1::Init();
        StartCoroutine(Enter(), gameObject);
        Log::Info(L"[i2] instalacion II arrancada");
    }

    void OnDestroy() override {
        if (m_hum) Sfx::Stop(m_hum);
        m_hum = 0;
        mapa2::Reset();
        fase1::Shutdown();
        accent::UseOrange();
        SplitView::Reset();
        Pointer::Clear();
        Views::ClearContext();
        Views::ClearRegistered();
        Sfx::Shutdown();
        GameFlow::Set(GameFlow::Stage::Skipped);
    }

    void OnUpdate(float dt) override {
        Sfx::Update();
        ApplyLamps();
        mapa2::Tick();
        fase1::Update(dt);

        InputActions& input = InputService::Actions();
        const bool paused = GameFlow::Paused();
        const bool space = input.Pressed("map_toggle");

        if (!paused) Views::Update(dt);

        if (mapa2::IsOpen()) {
            if (space || input.Pressed("view_back")) mapa2::Hide();
        } else if (!paused) {
            const bool place = mapa2::IsPlace(Views::Current());
            if (place && space) {
                mapa2::Show();
            } else if (input.Pressed("view_back") && !Views::AtHome()) {
                view_travel::Back();
            }
        }
        
        UpdateFocusGroups();

        const bool overStrip = SplitView::IsOpen() && InputService::Actions().CursorY() >= SplitView::PaneTop();
        if (paused || overStrip || mapa2::IsOpen() || GameFlow::Current() != GameFlow::Stage::Playing) Pointer::BlockThisFrame();
        Pointer::Update(FindActiveCamera(SceneService::Roots()));

        DrawHoverOutline(*gameObject, dt);
        SplitView::Draw(UiService::Frame(), dt);
        focusnav::Update(dt, mapa2::IsOpen());
        DrawBackBar(dt);
        const bool mapWanted = !paused && !mapa2::IsOpen() && mapa2::IsPlace(Views::Current()) && Views::Ready() &&
                               !Views::Cinematic() && !view_travel::Busy() &&
                               GameFlow::Current() == GameFlow::Stage::Playing;
        if (DrawMapButton(dt, mapWanted)) mapa2::Show();
        mapa2::Draw(dt);
        view_travel::Draw(dt);
    }

private:
    void CutPower() {
        m_lamps.clear();
        if (GameObject* lights = FindByPath(SceneService::MutableRoots(), "Luces")) {
            for (const auto& child : lights->children) {
                if (!child || !child->light) continue;
                const std::string& name = child->name;
                if (name.rfind("Camara_", 0) == 0 || name.rfind("Acel_", 0) == 0) {
                    child->active = false;
                    continue;
                }
                m_lamps.push_back({child.get(), child->light->intensity * kRoomLight,
                                   name.find("_relleno") != std::string::npos});
            }
        }
        for (const char* path : {"Mapa/Acelerador", "Maquina"}) {
            if (GameObject* node = FindByPath(SceneService::MutableRoots(), path)) Darken(*node);
        }
    }

    static void Darken(GameObject& node) {
        for (auto& sub : node.submeshMaterials) {
            for (const wchar_t* glow : kGlow) {
                if (sub.materialPath.find(glow) != std::wstring::npos) sub.materialPath = kOff;
            }
        }
        for (const auto& child : node.children) {
            if (child) Darken(*child);
        }
    }

    void ApplyLamps() {
        const bool extra = Settings::On("extra_lights");
        for (const Fixture& lamp : m_lamps) {
            lamp.node->active = !lamp.fill || extra;
            lamp.node->light->intensity = lamp.intensity * m_power;
        }
    }
    
    void UpdateFocusGroups() {
        if (!m_focusRoot) m_focusRoot = FindByPath(SceneService::MutableRoots(), "Enfoque");
        if (!m_focusRoot) return;
        const std::string& current = Views::Current();
        for (const auto& group : m_focusRoot->children) {
            if (group && group->active != (group->name == current)) group->active = group->name == current;
        }
    }

    Co Enter() {
        co_await WaitSeconds(kDarkHold);
        for (int frame = 0; frame < kWarmFrames; ++frame) co_await NextFrame();

        const bool gentle = Settings::ReduceFlashing();
        if (gentle) {
            m_power = 0.0f;
            ScreenFlash::Set({0.0f, 0.0f, 0.0f}, 0.0f);
        } else {
            ScreenFlash::Set({1.0f, 1.0f, 1.0f}, 1.0f);
        }
        Sfx::Play("lights_boom");
        Sfx::Play("lights_on", -6.0f);

        if (gentle) {
            for (float t = 0.0f; t < 0.6f; t += GameTime::Delta()) {
                m_power = 0.5f - 0.5f * std::cos(t / 0.6f * 3.14159265f);
                co_await NextFrame();
            }
        } else {
            co_await WaitSeconds(0.05f);
            co_await ScreenFlash::AlphaTo(0.0f, 0.3f);
            static const float kSteps[][2] = {{0.05f, 1.0f}, {0.04f, 0.15f}, {0.03f, 1.0f}, {0.03f, 0.45f}};
            for (const auto& step : kSteps) {
                m_power = step[1];
                co_await WaitSeconds(step[0]);
            }
        }
        m_power = 1.0f;
        m_hum = Sfx::Loop("fluoro_hum", kHumDb);
        GameFlow::Set(GameFlow::Stage::Playing);
        Log::Info(L"[i2] sala a la vista");
    }

    std::vector<Fixture> m_lamps;
    float m_power = 1.0f;
    GameObject* m_focusRoot = nullptr;
    VoiceId m_hum = 0;
};

STRACE_REGISTER_SCRIPT(Instalacion2)
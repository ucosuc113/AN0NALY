#include "Mapa2.h"
#include "FocusNav.h"
#include "Fase1.h"
#include "Fase2.h"
#include "Glow.h"
#include "Pantallas.h"
#include "Fase3.h"
#include "Fase4.h"
#include "finales/Finales.h"
#include "../../Services/Accent.h"
#include "../../Services/GhostFrame.h"

#include "../../Services/GameFlow.h"
#include "../../Services/SplitView.h"
#include "../../Services/HudOverlays.h"
#include "../../Services/Pointer.h"
#include "../../Services/ScreenFlash.h"
#include "../../Services/Settings.h"
#include "../../Services/Sfx.h"
#include "../../Services/ViewTravel.h"
#include "../../Services/Views.h"

#include "Engine/Audio/AudioService.h"
#include "Engine/Audio/LayeredMusic.h"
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

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;

namespace {

constexpr float kDarkHold = 0.8f;
constexpr int kWarmFrames = 4;
constexpr float kHumDb = -16.0f;
constexpr float kRoomLight = 1.0f;
constexpr float kPilot = 0.14f;
constexpr float kBackDb = -6.0f;
constexpr float kBackMute = -60.0f;
constexpr float kBackCross = 8.0f;

const wchar_t* const kBackFaces[4] = {L"vigilia", L"escarcha", L"bobina", L"orbita"};

const wchar_t* const kOff = L"Assets/Materials/mapa2/apagado.strmat";
const wchar_t* const kGlow[] = {L"panel_luz", L"led_violeta", L"led_ambar", L"led_verde", L"nucleo"};
const wchar_t* const kHexOff = L"panel_apagado";

struct Fixture {
    GameObject* node;
    float intensity;
    bool fill;
    bool pilot;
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
#ifndef NDEBUG
        input.BindKey("dev_skip", Key::F1);
        input.BindKey("dev_phase", Key::F2);
#endif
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

        glow::Clear();
        CutPower();
        fase1::Init();
        fase2::Init();
        fase3::Init();
        fase4::Init();
        finales::Init();
        pantallas::Init();
        StartCoroutine(Enter(), gameObject);
        Log::Info(L"[i2] instalacion II arrancada");
    }

    void OnDestroy() override {
        if (m_hum) Sfx::Stop(m_hum);
        m_hum = 0;
        m_back.Stop(0.5f);
        ghost_frame::Forget();
        glow::SetHexProgress(0.0f);
        mapa2::Reset();
        pantallas::Shutdown();
        fase4::Shutdown();
        finales::Shutdown();
        fase3::Shutdown();
        fase2::Shutdown();
        fase1::Shutdown();
        glow::Clear();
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
        UpdatePower(dt);
        ApplyLamps();
        mapa2::Tick();
        fase1::Update(dt);
        fase2::Update(dt);
        fase4::Update(dt);
        fase3::Update(dt);
        finales::Update(dt);
        pantallas::Update(dt, fase1::Mains());
        UpdateBack(dt);

        InputActions& input = InputService::Actions();
        const bool paused = GameFlow::Paused();
        const bool space = input.Pressed("map_toggle");
#ifndef NDEBUG
        if (input.Pressed("dev_skip") && !paused && GameFlow::Current() == GameFlow::Stage::Playing) {
            if (!fase1::Done()) {
                fase1::SkipStep();
            } else if (!fase2::Done()) {
                fase2::SkipStep();
            } else if (!fase3::Done()) {
                fase3::SkipStep();
            } else {
                fase4::SkipStep();
            }
        }
        if (input.Pressed("dev_phase") && !paused && !mapa2::IsOpen() && !view_travel::Busy() &&
            GameFlow::Current() == GameFlow::Stage::Playing) {
            if (!fase1::Done()) {
                fase1::SkipPhase();
            } else if (!fase2::Done()) {
                fase2::SkipPhase();
            } else if (!fase3::Done()) {
                fase3::SkipPhase();
            } else {
                fase4::Toggle();
            }
        }
#endif

        if (!paused) Views::Update(dt);

        if (mapa2::IsOpen()) {
            if (space || input.Pressed("view_back")) mapa2::Hide();
        } else if (!paused) {
            const bool place = mapa2::IsPlace(Views::Current());
            if (place && space) {
                mapa2::Show();
            } else if (input.Pressed("view_back") && !Views::AtHome() && !Views::Cinematic()) {
                view_travel::Back();
            }
        }
        {
            static float testClock = 0.0f;
            testClock += dt;
            if (std::getenv("CAM_TEST")) {
                if (testClock > 3.0f && testClock < 3.1f) {
                    Views::Register("TestCam", {1.0f, -0.25f, -8.1f}, {2.3f, -0.6f, -8.9f}, std::string());
                    Views::GoTo("TestCam");
                }
            }
        }
        UpdateFocusGroups();

        const bool overStrip = SplitView::IsOpen() && InputService::Actions().CursorY() >= SplitView::PaneTop();
        if (paused || overStrip || mapa2::IsOpen() || finales::Reporting() || GameFlow::Current() != GameFlow::Stage::Playing) Pointer::BlockThisFrame();
        Pointer::Update(FindActiveCamera(SceneService::Roots()));

        DrawHoverOutline(*gameObject, dt);
        SplitView::Draw(UiService::Frame(), dt);
        focusnav::Update(dt, mapa2::IsOpen());
        DrawBackBar(dt);
        const bool mapWanted = !paused && !finales::Reporting() && !mapa2::IsOpen() && mapa2::IsPlace(Views::Current()) && Views::Ready() &&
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
                                   name.find("_relleno") != std::string::npos, name.rfind("Potencia_luz", 0) == 0});
            }
        }
        if (GameObject* node = FindByPath(SceneService::MutableRoots(), "Mapa/Acelerador")) Darken(*node, 0);
        if (GameObject* node = FindByPath(SceneService::MutableRoots(), "Maquina")) Darken(*node, 1);
        if (GameObject* map = FindByPath(SceneService::MutableRoots(), "Mapa")) {
            for (const auto& child : map->children) {
                if (child && child->name != "Acelerador" && child->name != "Potencia") Darken(*child, 2);
            }
        }
        if (GameObject* node = FindByPath(SceneService::MutableRoots(), "Mandos/Compuerta_Ranura")) Darken(*node, 2);
    }

    static void Darken(GameObject& node, int group) {
        for (size_t i = 0; i < node.submeshMaterials.size(); ++i) {
            auto& sub = node.submeshMaterials[i];
            if (group == 0 && (sub.materialPath.find(kHexOff) != std::wstring::npos ||
                               sub.materialPath.find(L"panel_luz") != std::wstring::npos)) {
                DirectX::XMFLOAT3 lo{}, hi{};
                if (SubtreeBoundsWorld(node, lo, hi)) glow::NoteHexBounds(lo.y, hi.y);
                sub.materialPath = glow::HexMaterial();
                continue;
            }
            for (const wchar_t* lit : kGlow) {
                if (sub.materialPath.find(lit) != std::wstring::npos) {
                    glow::Remember(group, &node, i, sub.materialPath);
                    sub.materialPath = kOff;
                    break;
                }
            }
        }
        for (const auto& child : node.children) {
            if (child) Darken(*child, group);
        }
    }

    void UpdatePower(float dt) {
        const bool mains = fase1::Mains();
        if (mains && !m_mains) {
            m_mains = true;
            m_flick = 0.0f;
            glow::Restore(2, 0.0f, 1.01f);
            Sfx::Play("lights_boom", -4.0f);
            Sfx::Play("lights_on", -6.0f);
            if (!m_hum) m_hum = Sfx::Loop("fluoro_hum", kHumDb);
        } else if (!mains && m_mains) {
            m_mains = false;
            glow::Dim(2);
            if (m_hum) Sfx::Stop(m_hum);
            m_hum = 0;
        }
        if (!m_mains) {
            m_power = std::max(0.0f, m_power - dt * 8.0f);
            return;
        }
        m_flick += dt;
        if (Settings::ReduceFlashing()) {
            const float k = std::min(1.0f, m_flick / 0.6f);
            m_power = 0.5f - 0.5f * std::cos(k * 3.14159265f);
            return;
        }
        static const float kSteps[][2] = {{0.05f, 1.0f}, {0.04f, 0.15f}, {0.03f, 1.0f}, {0.03f, 0.45f}};
        float edge = 0.0f;
        m_power = 1.0f;
        for (const auto& step : kSteps) {
            edge += step[0];
            if (m_flick < edge) {
                m_power = step[1];
                break;
            }
        }
    }

    void ApplyLamps() {
        const bool extra = Settings::On("extra_lights");
        for (const Fixture& lamp : m_lamps) {
            lamp.node->active = !lamp.fill || extra;
            const float level = lamp.pilot ? std::max(m_power, kPilot) : m_power;
            lamp.node->light->intensity = lamp.intensity * level;
        }
    }
    
    void UpdateBack(float dt) {
        if (m_backBroken || (!m_mains && !m_back.Valid())) return;
        if (!m_back.Valid()) {
            std::wstring root = SceneService::ProjectRoot();
            if (!root.empty() && root.back() != L'/' && root.back() != L'\\') root += L'/';
            LayeredMusicDesc desc;
            for (const wchar_t* face : kBackFaces) {
                desc.layers.push_back(root + L"Assets/Audio/Instalacion2/Fondo/" + face + L".ogg");
                desc.layerVolumeDb.push_back(kBackMute);
            }
            desc.volumeDb = kBackMute;
            m_back = LayeredMusic::Play(desc);
            if (!m_back.Valid()) {
                m_backBroken = true;
                Log::Warn(L"[i2] faltan los fondos de Instalacion2/Fondo: sala sin musica");
                return;
            }
        }
        const int face = fase3::Done() ? 3 : fase2::Done() ? 2 : fase1::Done() ? 1 : 0;
        const bool heard = m_mains && !fase4::Running() && !AudioService::TrackPlaying();
        if (face != m_backFace) {
            m_backFace = face;
            Log::Info(std::wstring(L"[i2] fondo: ") + kBackFaces[face]);
        }
        const auto glide = [dt](float& level, float goal, float seconds) {
            const float before = level;
            const float step = dt / seconds;
            level = goal > level ? std::min(goal, level + step) : std::max(goal, level - step);
            return level != before;
        };
        const auto decibels = [](float level) { return level > 0.001f ? 20.0f * std::log10(level) : kBackMute; };
        const float cross = m_backLevel > 0.0f ? kBackCross : 0.05f;
        for (int i = 0; i < 4; ++i) {
            if (glide(m_backMix[i], i == face ? 1.0f : 0.0f, cross)) m_back.SetLayerVolumeDb(i, decibels(m_backMix[i]), 0.03f);
        }
        if (glide(m_backLevel, heard ? 1.0f : 0.0f, heard ? 5.0f : 1.0f)) m_back.SetVolumeDb(kBackDb + decibels(m_backLevel), 0.03f);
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
        for (float t = 0.0f; t < 1.2f; t += GameTime::Delta()) {
            ScreenFlash::Set({0.0f, 0.0f, 0.0f}, 1.0f - t / 1.2f);
            co_await NextFrame();
        }
        ScreenFlash::Set({0.0f, 0.0f, 0.0f}, 0.0f);
        GameFlow::Set(GameFlow::Stage::Playing);
        Log::Info(L"[i2] sala a oscuras, esperando la red");

        if (finales::TakeResume())
        {
            co_await BackToTheReactor();
        }
    }

    Co BackToTheReactor()
    {
        fase1::SkipPhase();
        co_await WaitSeconds(0.2f);
        fase2::SkipPhase();
        co_await WaitSeconds(0.2f);
        fase3::SkipPhase();
        co_await WaitSeconds(0.2f);
        fase4::Toggle();
        co_await NextFrame();
        fase4::Toggle();
        Log::Info(L"[i2] de vuelta al reactor sostenido");
    }

    std::vector<Fixture> m_lamps;
    float m_power = 0.0f;
    float m_flick = 0.0f;
    bool m_mains = false;
    GameObject* m_focusRoot = nullptr;
    VoiceId m_hum = 0;
    LayeredMusic m_back;
    int m_backFace = -1;
    float m_backMix[4]{};
    float m_backLevel = 0.0f;
    bool m_backBroken = false;
};

STRACE_REGISTER_SCRIPT(Instalacion2)
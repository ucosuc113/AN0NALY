#include "Fase3.h"
#include "Fase1.h"
#include "Fase2.h"
#include "Fase4.h"
#include "FocusNav.h"
#include "Chip.h"
#include "Pantallas.h"
#include "Glow.h"
#include "finales/Finales.h"
#include "../../Services/CinematicSkip.h"
#include "../../Services/Settings.h"
#include "../../Services/CinematicBars.h"
#include "../../Services/GameFlow.h"
#include "../../Services/GameWorld.h"
#include "../../Services/GhostFrame.h"
#include "../../Services/HudOverlays.h"
#include "../../Services/SafeArea.h"
#include "../../Services/Sfx.h"
#include "../../Services/SfxFile.h"
#include "../../Services/TransformMath.h"
#include "../../Services/Views.h"
#include "../../Services/ViewTravel.h"
#include "../../Services/MeshPoints.h"

#include "Engine/Audio/AudioService.h"
#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Text.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiDrawList.h"
#include "Engine/UI/UiService.h"

#include <DirectXMath.h>
#include <cctype>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;
namespace dx = DirectX;

using fase3::kAxisY;
using fase3::kMuzzle;
using fase3::Organ;
using fase3::Motion;

namespace {

constexpr const char* kTag = "MandoFase3";
constexpr const wchar_t* kMusicPath = L"Assets/Audio/Instalacion2/Fase3/inyeccion.ogg";
constexpr const wchar_t* kMusicBasePath = L"Assets/Audio/Instalacion2/05_fase2_confinamiento.ogg";
constexpr float kMusicDb = -5.0f;
constexpr float kMusicBaseDb = -7.0f;
constexpr float kMusicBackDb = -22.0f;
constexpr float kSilence = 66.6f;
constexpr float kLock = 67.2f;
constexpr float kDuckAt = 86.4f;
constexpr float kEnd = 92.0f;
constexpr float kRingEnergy = 0.299792f * 8.33f * 2804.0f / 1000.0f;
constexpr float kEnergyStep = 0.0056f;
constexpr float kPhaseStep = 22.5f;
constexpr float kPhaseTol = 12.0f;
constexpr float kOrbitTol = 0.6f;
constexpr float kOrbitStep = 0.5f;
constexpr float kCoupling = 0.15f;
constexpr int kBunches[5] = {1, 156, 912, 1380, 2748};
constexpr float kMegaJoulesPerBunch = 0.129f;
constexpr float kDumpLimit = 200.0f;

const char* const kInjectorName[4] = {"Iny1", "Iny2", "Iny4", "Iny5"};

const char* const kOwned[] = {
    "Iny1_Energia", "Iny2_Energia", "Iny4_Energia", "Iny5_Energia", "InyAxial_Energia", "Haz_Izq_Alineacion",
    "Haz_Der_Alineacion", "Haz_Izq_Fase", "Haz_Der_Fase", "Fase3_Paquetes", "Fase3_Inyectar_Tapa", "Fase3_Inyectar",
    "Fase3_Haz_Aguja", "Potencia_Fase3_Aguja",
};

struct Ring {
    float h0 = 0.0f;
    float v0 = 0.0f;
    float phase0 = 0.0f;
    int ch = 0;
    int cv = 0;
    int dial = 0;
    bool vertical = false;
    float tiltX = 0.0f;
    float tiltZ = 0.0f;
    float seenH = 0.0f;
    float seenV = 0.0f;
    float seenPhase = 0.0f;
};

struct Sim {
    bool released = false;
    int lever[4]{};
    int ideal[4]{};
    Ring ring[2];
    int bunch = 0;
    bool cover = false;
    bool permit = false;
    int rearmSeen = 0;
    int kickBase = 0;
    int pilot = 0;
    int pilotLever = 0;
    bool pilotFlying = false;
    bool fresh = false;
    float press = 0.0f;
    bool seq = false;
    bool done = false;
    float clock = 0.0f;
    size_t cut = 0;
    size_t line = 0;
    int fired = 0;
    int surge = 0;
    bool locked = false;
    bool ducked = false;
    float hint = 0.0f;
};

struct Check {
    bool ok;
    const char* tag;
    std::string hint;
    std::string box;
    std::string node;
};

struct Later {
    float at;
    std::function<void()> run;
};

struct Toast {
    std::string text;
    bool good = true;
    float left = 0.0f;
};

struct Shot {
    float t;
    const char* box;
    dx::XMFLOAT3 eye0;
    dx::XMFLOAT3 eye1;
    dx::XMFLOAT3 target0;
    dx::XMFLOAT3 target1;
    float fov0;
    float fov1;
    float roll0;
    float roll1;
};

constexpr Shot Box(float t, const char* box, float push) {
    return Shot{t, box, {0.0f, 0.0f, push}, {}, {}, {}, 0.0f, 0.0f, 0.0f, 0.0f};
}

constexpr float kDrain = 57.6f;
constexpr float kFireAt[6] = {9.6f, 14.4f, 19.2f, 24.0f, 48.0f, 52.8f};
constexpr float kLeaveAt[6] = {57.6f, 58.2f, 58.8f, 59.4f, 60.0f, 60.6f};
constexpr Shot kShots[] = {
    Box(0.0f, "Mesa_Encendido", 0.05f),
    {3.6f, nullptr, {0.0f, 0.2f, -3.6f}, {0.0f, 0.1f, -3.0f}, {0.0f, -3.4f, 27.0f}, {0.0f, -2.4f, 53.0f}, 52.0f, 38.0f, 0.0f, 0.0f},
    {9.6f, nullptr, {-19.0f, 5.5f, 29.0f}, {-20.5f, 5.0f, 30.5f}, {-28.0f, 3.8f, 36.8f}, {-28.5f, 3.9f, 37.0f}, 46.0f, 38.0f, -7.0f, -3.0f},
    {12.0f, nullptr, {-22.0f, -3.0f, 11.0f}, {-26.0f, -3.5f, 12.5f}, {-33.0f, -4.0f, 26.0f}, {-32.0f, -4.5f, 26.0f}, 44.0f, 38.0f, 0.0f, 4.0f},
    {14.4f, nullptr, {-20.0f, 6.5f, 8.0f}, {-9.0f, -2.5f, 16.0f}, {-28.0f, 3.8f, 15.5f}, {-15.5f, -4.5f, 26.0f}, 42.0f, 36.0f, 5.0f, -3.0f},
    {19.2f, nullptr, {18.0f, -0.5f, 32.5f}, {19.5f, 0.5f, 33.5f}, {28.0f, 4.0f, 36.8f}, {28.5f, 4.0f, 37.0f}, 48.0f, 40.0f, 7.0f, 3.0f},
    {21.6f, nullptr, {2.0f, -8.0f, 18.0f}, {6.0f, -6.5f, 20.0f}, {22.0f, -4.0f, 26.0f}, {20.0f, -4.5f, 26.0f}, 42.0f, 36.0f, -5.0f, 0.0f},
    {24.0f, nullptr, {20.0f, 6.5f, 8.0f}, {0.0f, -2.0f, 5.0f}, {28.0f, 3.8f, 15.5f}, {0.0f, -4.5f, 26.0f}, 42.0f, 64.0f, -5.0f, 0.0f},
    {28.8f, nullptr, {-3.0f, -1.5f, 14.0f}, {-6.5f, -2.5f, 16.0f}, {-22.0f, -4.0f, 27.0f}, {-20.0f, -4.5f, 26.0f}, 50.0f, 42.0f, -4.0f, 0.0f},
    {33.6f, nullptr, {3.0f, -8.5f, 14.0f}, {6.5f, -7.0f, 16.0f}, {22.0f, -3.5f, 27.0f}, {20.0f, -4.5f, 26.0f}, 50.0f, 42.0f, 4.0f, 0.0f},
    {38.4f, nullptr, {-20.0f, 10.0f, 14.0f}, {-15.0f, 4.0f, 12.0f}, {-41.0f, -1.0f, 25.0f}, {-41.0f, -3.5f, 26.0f}, 56.0f, 48.0f, 6.0f, 0.0f},
    {43.2f, nullptr, {20.0f, -13.0f, 14.0f}, {15.0f, -8.0f, 12.0f}, {41.0f, -5.0f, 25.0f}, {41.0f, -4.5f, 26.0f}, 56.0f, 48.0f, -6.0f, 0.0f},
    {48.0f, nullptr, {7.0f, -9.0f, 13.0f}, {4.0f, -11.0f, 16.0f}, {0.0f, -21.0f, 26.0f}, {0.0f, -15.0f, 26.0f}, 50.0f, 42.0f, 0.0f, 7.0f},
    {52.8f, nullptr, {-7.0f, 3.0f, 13.0f}, {-4.0f, 5.5f, 16.0f}, {0.0f, 19.0f, 26.0f}, {0.0f, 14.0f, 26.0f}, 50.0f, 42.0f, 0.0f, -7.0f},
    {57.6f, nullptr, {0.0f, 9.0f, 6.0f}, {0.0f, -4.0f, 4.0f}, {0.0f, -2.0f, 30.0f}, {0.0f, -4.5f, 26.0f}, 70.0f, 58.0f, 0.0f, 0.0f},
    {62.4f, nullptr, {3.0f, -4.0f, 24.5f}, {-3.5f, -4.4f, 25.6f}, {-13.0f, -4.5f, 26.0f}, {-13.0f, -4.5f, 26.0f}, 48.0f, 34.0f, 0.0f, -10.0f},
    {64.8f, nullptr, {-3.0f, -5.0f, 24.5f}, {3.5f, -4.6f, 25.6f}, {13.0f, -4.5f, 26.0f}, {13.0f, -4.5f, 26.0f}, 48.0f, 34.0f, 0.0f, 10.0f},
    {66.6f, nullptr, {0.0f, -4.5f, 9.0f}, {0.0f, -4.5f, 9.0f}, {0.0f, -4.5f, 26.0f}, {0.0f, -4.5f, 26.0f}, 54.0f, 54.0f, 0.0f, 0.0f},
    {67.2f, nullptr, {0.0f, -4.5f, 9.0f}, {0.0f, -2.5f, 2.6f}, {0.0f, -4.5f, 26.0f}, {0.0f, -4.5f, 26.0f}, 54.0f, 76.0f, 0.0f, 0.0f},
    {72.0f, nullptr, {-4.0f, -2.0f, 20.0f}, {-11.0f, 1.5f, 13.0f}, {-15.0f, -4.5f, 26.0f}, {-24.0f, -4.5f, 26.0f}, 46.0f, 52.0f, -8.0f, 0.0f},
    {74.4f, nullptr, {4.0f, -7.0f, 20.0f}, {11.0f, -9.5f, 13.0f}, {15.0f, -4.5f, 26.0f}, {24.0f, -4.5f, 26.0f}, 46.0f, 52.0f, 8.0f, 0.0f},
    {76.8f, nullptr, {-19.0f, 13.0f, 9.0f}, {17.0f, 10.0f, 7.0f}, {-2.0f, -4.5f, 27.0f}, {3.0f, -4.5f, 27.0f}, 58.0f, 60.0f, -6.0f, 6.0f},
    {81.6f, nullptr, {0.0f, -10.0f, 14.0f}, {0.0f, 0.2f, 1.6f}, {0.0f, -4.5f, 26.0f}, {0.0f, -4.4f, 26.0f}, 50.0f, 62.0f, 0.0f, 0.0f},
    {86.4f, nullptr, {0.0f, 0.2f, -3.0f}, {0.0f, 0.2f, -3.8f}, {0.0f, -4.5f, 26.0f}, {0.0f, -4.0f, 26.0f}, 50.0f, 54.0f, 0.0f, 0.0f},
};
constexpr size_t kShotCount = sizeof(kShots) / sizeof(kShots[0]);

struct Line {
    float t;
    const char* text;
    bool ok;
};

constexpr Line kLines[] = {
    {0.8f, "BEAM INJECTION", false},
    {4.8f, "ALL POWER TO THE INJECTORS", false},
    {9.6f, "INJECTOR 1 FILLS THE LEFT EMITTER", false},
    {14.4f, "INJECTOR 2 BRINGS IT TO HALF", false},
    {19.2f, "INJECTOR 4 FILLS THE RIGHT EMITTER", false},
    {24.0f, "INJECTOR 5 BRINGS IT TO HALF", false},
    {28.8f, "BOTH EMITTERS SHARE ONE GRID", false},
    {38.4f, "BUNCHES LOCKING, WALL OVERHEATING", false},
    {48.0f, "VERTICALS IN, CONTAINMENT STRAINED", false},
    {57.6f, "INJECTORS OUT, ALL BEAM TO THE MAIN EMITTERS", false},
    {66.6f, "", false},
    {67.2f, "BOTH BEAMS STORED", true},
    {76.8f, "1380 BUNCHES STABLE, WALL DAMAGED", true},
    {81.6f, "TRACING THE LINE OF FIRE", false},
    {86.4f, "MAIN EMITTERS ARMED", true},
};
constexpr size_t kLineCount = sizeof(kLines) / sizeof(kLines[0]);

struct Mark {
    float t;
    float v;
};

constexpr float kSurgeAt[] = {9.6f,  14.4f, 19.2f, 24.0f, 28.8f, 33.6f, 38.4f, 43.2f,
                              48.0f, 52.8f, 57.6f, 60.0f, 62.4f, 63.6f, 64.8f, 66.0f};
constexpr Mark kStrain[] = {{0.0f, 0.1f},  {9.6f, 0.25f},  {28.8f, 0.45f}, {48.0f, 0.7f},  {57.6f, 0.85f}, {66.5f, 1.0f},
                            {66.6f, 0.0f}, {67.19f, 0.0f}, {67.2f, 1.0f},  {76.8f, 0.55f}, {86.4f, 0.3f},  {92.0f, 0.2f}};
constexpr Mark kDamage[] = {{0.0f, 0.0f},   {19.2f, 0.0f},  {48.0f, 0.14f}, {57.6f, 0.24f},
                            {66.6f, 0.42f}, {67.2f, 0.46f}, {71.0f, 0.62f}, {92.0f, 0.62f}};
constexpr Mark kShed[] = {{0.0f, 0.0f},  {9.6f, 0.75f}, {24.0f, 0.55f}, {38.4f, 0.35f}, {57.6f, 0.6f},
                          {66.0f, 1.0f}, {67.2f, 0.0f}, {76.8f, 0.1f},  {92.0f, 0.3f}};
constexpr Mark kExposure[] = {{0.0f, 0.0f},    {9.6f, 0.15f},  {28.8f, 0.2f},  {57.6f, 0.25f}, {66.5f, 0.0f},
                              {66.6f, -0.2f},  {67.19f, -0.2f}, {67.2f, 0.8f}, {69.0f, 0.3f},  {86.4f, 0.1f}, {92.0f, 0.0f}};
constexpr Mark kContrast[] = {{0.0f, 1.0f}, {9.6f, 1.15f}, {57.6f, 1.18f}, {66.6f, 1.25f}, {76.8f, 1.12f}, {92.0f, 1.0f}};
constexpr Mark kSaturation[] = {{0.0f, 1.0f}, {7.2f, 0.7f}, {9.6f, 1.05f}, {66.5f, 1.15f}, {67.2f, 1.25f}, {92.0f, 1.0f}};
constexpr Mark kKey[] = {{0.0f, 0.6f},  {7.0f, 0.0f},   {9.59f, 0.0f},  {9.6f, 0.75f}, {57.6f, 0.8f}, {66.0f, 0.12f},
                         {66.6f, 0.0f}, {67.19f, 0.0f}, {67.2f, 1.9f},  {70.0f, 1.0f}, {84.0f, 0.7f}, {92.0f, 0.6f}};
constexpr Mark kDrive[] = {{0.0f, 1.0f},   {6.0f, 0.0f},   {9.6f, 0.0f},  {14.4f, 0.4f}, {28.8f, 0.8f}, {48.0f, 1.2f},
                           {57.6f, 1.5f},  {66.5f, 2.4f},  {66.6f, 0.0f}, {67.19f, 0.0f}, {67.2f, 2.6f}, {76.8f, 1.8f},
                           {86.4f, 1.2f},  {92.0f, 0.5f}};


class Control : public Interactable {
public:
    Control(GameObject* node, Motion motion, float unit, std::function<float()> show, std::function<void()> click,
            std::function<void(int)> wheel, std::function<float()> side)
        : m_node(node), m_motion(motion), m_unit(unit), m_show(std::move(show)), m_side(std::move(side)),
          m_click(std::move(click)), m_wheel(std::move(wheel)) {
        for (int i = 0; i < 3; ++i) {
            m_pos[i] = node->transform.position[i];
            m_rot[i] = node->transform.rotation[i];
        }
    }

    bool InteractEnabled() const override;
    void OnClicked(const RaycastHit&) override { m_click(); }
    void OnWheel(int direction) override {
        if (m_wheel) m_wheel(direction);
    }

    void Animate(float dt) {
        const float ease = 1.0f - std::exp(-14.0f * dt);
        m_now += (m_show() - m_now) * ease;
        if (m_side) m_nowSide += (m_side() - m_nowSide) * ease;
        const dx::XMMATRIX base = dx::XMMatrixRotationRollPitchYaw(
            dx::XMConvertToRadians(m_rot[0]), dx::XMConvertToRadians(m_rot[1]), dx::XMConvertToRadians(m_rot[2]));
        const float a = dx::XMConvertToRadians(m_unit * m_now);
        dx::XMMATRIX r = base;
        if (m_motion == Motion::Turn) r = dx::XMMatrixRotationY(a) * base;
        if (m_motion == Motion::Tilt) r = dx::XMMatrixRotationX(a) * base;
        if (m_motion == Motion::Stick) {
            r = dx::XMMatrixRotationX(a) * dx::XMMatrixRotationZ(dx::XMConvertToRadians(m_unit * m_nowSide)) * base;
        }
        if (m_motion == Motion::Slide || m_motion == Motion::Press) {
            dx::XMFLOAT3 axis{};
            dx::XMStoreFloat3(&axis, dx::XMVector3Normalize(m_motion == Motion::Press ? base.r[1] : base.r[2]));
            m_node->transform.position[0] = m_pos[0] + axis.x * m_unit * m_now;
            m_node->transform.position[1] = m_pos[1] + axis.y * m_unit * m_now;
            m_node->transform.position[2] = m_pos[2] + axis.z * m_unit * m_now;
            return;
        }
        const dx::XMFLOAT3 e = EulerDegreesOf(r);
        m_node->transform.rotation[0] = e.x;
        m_node->transform.rotation[1] = e.y;
        m_node->transform.rotation[2] = e.z;
    }

private:
    GameObject* m_node;
    Motion m_motion;
    float m_unit;
    std::function<float()> m_show;
    std::function<float()> m_side;
    std::function<void()> m_click;
    std::function<void(int)> m_wheel;
    float m_pos[3]{};
    float m_rot[3]{};
    float m_now = 0.0f;
    float m_nowSide = 0.0f;
};

enum class Move { X, Z, Pitch, Yaw };

struct Part {
    GameObject* node;
    Move move;
    float amount;
    float at;
    float leave;
    float base;
    float now;
    int injector;
};

struct Fold {
    GameObject* node;
    Move move;
    float amount;
    int side;
    Organ organ;
    int index;
    float now;
};

struct Lamp {
    GameObject* node;
    std::string slot;
    dx::XMFLOAT3 glow;
    int side;
    Organ organ;
    int index;
};

struct Rig {
    GameObject* node;
    float intensity;
    dx::XMFLOAT3 pos;
    dx::XMFLOAT3 color;
};

Sim g_s;
std::vector<Check> g_checks;
std::vector<Later> g_later;
std::vector<std::unique_ptr<Control>> g_controls;
std::vector<std::pair<GameObject*, bool>> g_tagged;
std::vector<std::function<void(float)>> g_needles;
std::vector<Part> g_parts;
std::vector<Fold> g_folds;
std::vector<Lamp> g_leds;
std::vector<Rig> g_rigs;
std::vector<Rig> g_room;
std::vector<Rig> g_desk;
Toast g_toast;
std::string g_place;
std::string g_targetBox;
std::string g_targetNode;
GameObject* g_owner = nullptr;
GameObject* g_camera = nullptr;
float g_fov = 0.0f;
ColorGrading g_grade;
bool g_cinema = false;
bool g_active = false;
bool g_ready = false;
float g_clock = 0.0f;
VoiceId g_music = kInvalidVoice;
std::mt19937 g_rng;

bool Control::InteractEnabled() const { return g_active; }

GameObject* Mando(const std::string& name) {
    GameObject* root = FindByPath(SceneService::MutableRoots(), "Mandos");
    if (!root) return nullptr;
    for (const auto& child : root->children) {
        if (child && child->name == name) return child.get();
    }
    return nullptr;
}

void After(float seconds, std::function<void()> run) { g_later.push_back({g_clock + seconds, std::move(run)}); }

void Say(const std::string& text, bool good) {
    g_toast.text = text;
    g_toast.good = good;
    g_toast.left = 4.0f;
}

void Beep(bool fast) { sfxfile::Play(fast ? "beep_warn_rapido" : "beep_warn", -14.0f); }

float Clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

float Smooth(float u) {
    u = Clamp01(u);
    return u * u * (3.0f - 2.0f * u);
}

float Frac(float v) { return v - std::floor(v); }

template <typename... Args>
std::string Format(const char* pattern, Args... args) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), pattern, args...);
    return buf;
}

std::wstring ProjectFile(const wchar_t* relative) {
    std::wstring root = SceneService::ProjectRoot();
    if (!root.empty() && root.back() != L'/' && root.back() != L'\\') root += L'/';
    return root + relative;
}

float Wrap(float degrees) {
    degrees = std::fmod(degrees + 180.0f, 360.0f);
    if (degrees < 0.0f) degrees += 360.0f;
    return degrees - 180.0f;
}

float Energy(int i) { return kRingEnergy + static_cast<float>(g_s.lever[i] - g_s.ideal[i]) * kEnergyStep; }

float PerMille(int i) { return (Energy(i) / kRingEnergy - 1.0f) * 1000.0f; }

bool Matched(int i) { return g_s.lever[i] == g_s.ideal[i]; }

int MatchedCount() {
    int n = 0;
    for (int i = 0; i < 4; ++i) n += Matched(i) ? 1 : 0;
    return n;
}

float TrueH(const Ring& r) { return r.h0 - kOrbitStep * r.ch + kCoupling * r.cv; }
float TrueV(const Ring& r) { return r.v0 - kOrbitStep * r.cv + kCoupling * r.ch; }
float TruePhase(const Ring& r) { return Wrap(r.phase0 + kPhaseStep * r.dial); }

bool OrbitGood(const Ring& r) { return std::fabs(r.seenH) <= kOrbitTol && std::fabs(r.seenV) <= kOrbitTol; }

bool RingGood(const Ring& r) { return OrbitGood(r) && std::fabs(r.seenPhase) <= kPhaseTol; }

bool OrbitVerified() { return g_s.fresh && RingGood(g_s.ring[0]) && RingGood(g_s.ring[1]); }

float BeamCurrent() {
    if (g_s.done) return 1.0f;
    if (!g_s.seq) return g_s.pilotFlying ? 0.05f : 0.0f;
    return Smooth((g_s.clock - kFireAt[0]) / (48.0f - kFireAt[0]));
}

bool CryoMargin() {
    return fase1::CryoHolding() && fase1::Temperature() <= 2.15f && fase1::PumpFlow(2) >= 3 && fase1::PumpFlow(3) >= 3;
}

bool PowerReady() {
    return fase2::Split(0) == 1 && fase2::Split(1) == 2 && fase2::Split(2) == 3 &&
           std::fabs(fase2::BusVoltage() - 1.0f) <= 0.025f && !fase2::TransferClosed();
}

bool Tested() { return fase2::Kicks() > g_s.kickBase; }

bool PermitBase() { return PowerReady() && Tested() && fase2::Bank() >= 0.90f && CryoMargin() && fase1::EmergencyOk(); }

std::vector<Check> BuildChecks() {
    std::vector<Check> list;
    const auto add = [&list](bool ok, const char* tag, std::string hint, const char* box, std::string node) {
        list.push_back({ok, tag, std::move(hint), box, std::move(node)});
    };
    add(fase2::Split(0) == 1, "MAGBUS", "Field is flat: magnet share down to 1", "Mesa_Potencia", "Mesa_Reparto_Imanes");
    add(fase2::Split(2) == 3, "HE SHR", "Cooling share to 3", "Mesa_Potencia", "Mesa_Reparto_Refri");
    add(fase2::Split(1) == 2, "RF PWR", "Radio-frequency share to 2", "Mesa_Potencia", "Mesa_Reparto_Radiofrec");
    add(std::fabs(fase2::BusVoltage() - 1.0f) <= 0.025f, "BUS V", "RF load sags the bus: retune the tap", "Mesa_Potencia",
        "Mesa_Pot_Tap");
    add(!fase2::TransferClosed(), "ISOLAT", "Open the transfer: the bank now feeds the dump kickers", "Mesa_Potencia",
        "Mesa_Transferencia");
    std::string testNode = "Mesa_Carga";
    std::string testHint = "Charge the kicker bank";
    if (fase2::Bank() >= 0.95f) {
        testNode = fase2::Charging() ? "Mesa_Carga" : "Mesa_Descarga";
        testHint = fase2::Charging() ? "Stop charging before the test" : "Test fire the dump kickers";
    }
    add(Tested(), "DMPTST", testHint, "Mesa_Potencia", testNode);
    add(Tested() && fase2::Bank() >= 0.95f, "KICKER", "Recharge the kicker bank", "Mesa_Potencia", "Mesa_Carga");
    const int weak = fase1::PumpFlow(2) < 3 ? 3 : (fase1::PumpFlow(3) < 3 ? 4 : 0);
    std::string cryoHint = "Raise pump " + std::to_string(weak) + " to mark 3";
    std::string cryoNode = weak == 4 ? "Mesa_Bomba4_Caudal" : "Mesa_Bomba3_Caudal";
    if (!fase1::CryoHolding()) {
        cryoHint = "Cryogenics lost: check pumps, valves and power";
        cryoNode = fase1::PumpRunning(2) ? "Mesa_Bomba4_Marcha" : "Mesa_Bomba3_Marcha";
    } else if (weak == 0) {
        cryoHint = "Wait: magnets cooling below 2.15 K";
    }
    add(CryoMargin(), "CRYO", cryoHint, "Mesa_Refri", cryoNode);
    add(g_s.permit, "PERMIT", "Rearm to grant the beam permit", "Mesa_Potencia", "Mesa_Rearme");
    int wrong = 0;
    while (wrong < 3 && Matched(wrong)) ++wrong;
    const std::string injector = kInjectorName[wrong];
    list.push_back({MatchedCount() == 4, "ENERGY", "Match every injector to the ring momentum", "Pantalla_" + injector,
                    injector + "_Energia"});
    std::string orbitNode = "InyAxial_Energia";
    std::string orbitBox = "Pantalla_InyAxial";
    std::string orbitHint = g_s.pilot == 0 ? "FIRE THE AXIAL PILOT" : "FIRE THE PILOT AGAIN";
    if (g_s.pilot > 0) {
        for (int i = 0; i < 2; ++i) {
            const Ring& r = g_s.ring[i];
            if (RingGood(r)) continue;
            const bool phase = OrbitGood(r);
            orbitNode = std::string("Haz_") + (i == 0 ? "Izq" : "Der") + (phase ? "_Fase" : "_Alineacion");
            orbitBox = "Mesa_Encendido";
            orbitHint = std::string("CLICK: ") + (phase ? "TUNE PHASE " : "CENTRE BEAM ") + (i == 0 ? "1" : "2");
            break;
        }
    }
    list.push_back({OrbitVerified(), "ORBIT", orbitHint, orbitBox, orbitNode});
    add(kBunches[g_s.bunch] == 1380, "FILL", "Bunches: enough luminosity, under the dump limit", "Mesa_Encendido",
        "Fase3_Paquetes");
    add(g_s.cover, "COVER", "Lift the injection cover", "Mesa_Encendido", "Fase3_Inyectar_Tapa");
    return list;
}

bool AllOk() {
    for (const Check& c : g_checks) {
        if (!c.ok) return false;
    }
    return true;
}

bool Gate() {
    if (!g_s.released) {
        Beep(false);
        Say("Phase 2 must be complete first", false);
        return false;
    }
    if (g_s.seq || g_s.done) {
        Beep(false);
        Say("Beam in the machine: controls locked", false);
        return false;
    }
    return true;
}

void SetLever(int i, int v) {
    if (!fase4::Adjustable() && !Gate()) return;
    v = std::clamp(v, 0, 8);
    if (v == g_s.lever[i]) return;
    sfxfile::Play(v > g_s.lever[i] ? "palanca_sube" : "palanca_baja", -6.0f);
    g_s.lever[i] = v;
    if (Matched(i)) sfxfile::Play("luz_tablero", -10.0f);
}

void Correct(Ring& r) {
    r.seenH = TrueH(r);
    r.seenV = TrueV(r);
    r.seenPhase = TruePhase(r);
}
bool ScanInstead(int i, int direction) {
    if (!fase4::Preparing()) return false;
    fase4::Scan(i, direction);
    g_s.ring[i].tiltZ = direction < 0 ? -1.0f : 1.0f;
    After(0.15f, [i] { g_s.ring[i].tiltZ = 0.0f; });
    return true;
}
void Nudge(int i, int direction) {
    if (ScanInstead(i, direction)) return;
    if (!Gate()) return;
    Ring& r = g_s.ring[i];
    int& value = r.vertical ? r.cv : r.ch;
    value = std::clamp(value + direction, -8, 8);
    (r.vertical ? r.tiltX : r.tiltZ) = static_cast<float>(direction);
    After(0.15f, [i] {
        g_s.ring[i].tiltX = 0.0f;
        g_s.ring[i].tiltZ = 0.0f;
    });
    g_s.fresh = false;
    if (g_s.pilot > 0) Correct(r);
    sfxfile::Play("boton_pulsa", -10.0f);
}

void Steer(int i) {
    if (ScanInstead(i, 0)) return;
    if (!Gate()) return;
    Ring& r = g_s.ring[i];
    const std::string beam = i == 0 ? "Beam 1" : "Beam 2";
    if (g_s.pilotFlying) return;
    if (g_s.pilot == 0) {
        Beep(false);
        Say("Fire the axial pilot first: no orbit to read", false);
        return;
    }
    if (OrbitGood(r)) {
        sfxfile::Play("luz_tablero", -10.0f);
        Say(beam + " is centred", true);
        return;
    }
    r.vertical = std::fabs(r.seenV) > std::fabs(r.seenH);
    Nudge(i, (r.vertical ? r.seenV : r.seenH) > 0.0f ? 1 : -1);
    if (OrbitGood(r)) sfxfile::Play("luz_tablero", -8.0f);
    Say(beam + Format(" X%+.1f Y%+.1f mm", r.seenH, r.seenV) + (OrbitGood(r) ? ": centred" : ""), OrbitGood(r));
}

void Dial(int i, int v) {
    if (!Gate()) return;
    Ring& r = g_s.ring[i];
    r.dial = (v + 16) % 16;
    g_s.fresh = false;
    if (g_s.pilot > 0) Correct(r);
    sfxfile::Play("perilla", -6.0f);
}

void Tune(int i) {
    if (!Gate()) return;
    Ring& r = g_s.ring[i];
    const std::string beam = i == 0 ? "Beam 1" : "Beam 2";
    if (g_s.pilotFlying) return;
    if (g_s.pilot == 0) {
        Beep(false);
        Say("Fire the axial pilot first: no phase to read", false);
        return;
    }
    if (std::fabs(r.seenPhase) > kPhaseTol) Dial(i, r.dial + (r.seenPhase > 0.0f ? -1 : 1));
    const bool good = std::fabs(r.seenPhase) <= kPhaseTol;
    if (good) sfxfile::Play("luz_tablero", -8.0f);
    Say(beam + Format(" phase %+.0f deg", r.seenPhase) + (good ? ": captured" : ""), good);
}

void Bunches(int v) {
    if (!Gate()) return;
    g_s.bunch = (v + 5) % 5;
    sfxfile::Play("perilla", -6.0f);
    if (kBunches[g_s.bunch] * kMegaJoulesPerBunch > kDumpLimit) {
        Beep(false);
        Say("Stored energy exceeds the dump absorber", false);
    }
}

void Pilot() {
    if (!Gate()) return;
    if (g_s.pilotFlying) return;
    g_s.pilotLever = 1;
    After(0.3f, [] {
        g_s.pilotLever = 0;
        sfxfile::Play("palanca_baja", -9.0f);
    });
    sfxfile::Play("palanca_sube", -5.0f);
    if (!g_s.permit) {
        Beep(true);
        Say("No beam permit: the dump is not ready", false);
        return;
    }
    g_s.pilotFlying = true;
    g_s.fresh = false;
    sfxfile::Play("Fase3/piloto", -8.0f);
    After(1.4f, [] {
        if (!g_s.pilotFlying) return;
        g_s.pilotFlying = false;
        for (Ring& r : g_s.ring) {
            r.seenH = TrueH(r);
            r.seenV = TrueV(r);
            r.seenPhase = TruePhase(r);
        }
        g_s.fresh = true;
        ++g_s.pilot;
        Say(OrbitVerified() ? "Pilot: both orbits closed and captured" : "Pilot: click the sticks to centre the beams",
            OrbitVerified());
    });
}

void Cover() {
    if (!Gate()) return;
    g_s.cover = !g_s.cover;
    sfxfile::Play("tapa_levanta", -6.0f);
}

void RegisterBox(const char* name) {
    if (Views::Has(name)) return;
    GameObject* box = focusnav::FindBox(name);
    dx::XMFLOAT3 eye{}, target{};
    if (box && focusnav::Framing(*box, eye, target)) {
        Views::Register(name, eye, target, box->parent ? box->parent->name : std::string());
    }
}

void EndCinema() {
    if (!g_cinema) return;
    g_cinema = false;
    if (g_camera && g_camera->camera) {
        g_camera->camera->fovYDegrees = g_fov;
        g_camera->camera->grade = g_grade;
    }
    const auto restore = [](const Rig& rig) {
        rig.node->transform.position[0] = rig.pos.x;
        rig.node->transform.position[1] = rig.pos.y;
        rig.node->transform.position[2] = rig.pos.z;
        if (!rig.node->light) return;
        rig.node->light->intensity = rig.intensity;
        rig.node->light->color = rig.color;
    };
    for (const Rig& rig : g_rigs) restore(rig);
    for (const Rig& rig : g_room) {
        restore(rig);
        rig.node->active = false;
    }
}

void StartSequence() {
    Sim& s = g_s;
    s.seq = true;
    s.clock = 0.0f;
    s.cut = 0;
    s.line = 0;
    s.fired = 0;
    s.surge = 0;
    s.locked = false;
    s.ducked = false;
    RegisterBox("Mesa_Encendido");
    g_camera = FindActiveCamera(SceneService::MutableRoots());
    if (g_camera && g_camera->camera) {
        g_fov = g_camera->camera->fovYDegrees;
        g_grade = g_camera->camera->grade;
        g_cinema = true;
    }
    Views::SetCinematic(true);
    StartCoroutine(CinematicBars::Show(), g_owner);
    g_music = AudioService::PlayTrackFile(ProjectFile(kMusicPath), kMusicDb, false);
    if (g_music == kInvalidVoice) {
        g_music = AudioService::PlayTrackFile(ProjectFile(kMusicBasePath), kMusicBaseDb, false);
        Log::Warn(L"[f3] falta inyeccion.ogg: suena la pista base");
    }
    Log::Info(L"[f3] inyeccion en marcha");
}

void PressInject() {
    if (!Gate()) return;
    g_s.press = 1.0f;
    After(0.18f, [] { g_s.press = 0.0f; });
    sfxfile::Play("boton_pulsa", -4.0f);
    for (const Check& c : g_checks) {
        if (!c.ok) {
            Beep(true);
            Say(c.hint, false);
            return;
        }
    }
    StartSequence();
}

void Bind(const std::string& name, Motion motion, float unit, std::function<float()> show, std::function<void()> click,
          std::function<void(int)> wheel = {}, std::function<float()> side = {}) {
    GameObject* node = Mando(name);
    if (!node) {
        Log::Warn(L"[f3] no esta el mando " + Utf8ToWide(name));
        return;
    }
    auto control = std::make_unique<Control>(node, motion, unit, std::move(show), std::move(click), std::move(wheel),
                                             std::move(side));
    GameWorld::Register(node, control.get());
    bool added = false;
    if (std::find(node->scripts.begin(), node->scripts.end(), kTag) == node->scripts.end()) {
        node->scripts.push_back(kTag);
        added = true;
    }
    g_tagged.push_back({node, added});
    g_controls.push_back(std::move(control));
}

void BindNeedle(const std::string& name, std::function<float()> value) {
    GameObject* node = Mando(name);
    if (!node) return;
    const dx::XMMATRIX base = dx::XMMatrixRotationRollPitchYaw(dx::XMConvertToRadians(node->transform.rotation[0]),
                                                               dx::XMConvertToRadians(node->transform.rotation[1]),
                                                               dx::XMConvertToRadians(node->transform.rotation[2]));
    const dx::XMVECTOR normal = dx::XMVector3Normalize(base.r[1]);
    dx::XMVECTOR up = dx::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    up = dx::XMVectorSubtract(up, dx::XMVectorMultiply(normal, dx::XMVector3Dot(up, normal)));
    if (dx::XMVectorGetX(dx::XMVector3Length(up)) < 0.2f) up = dx::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
    up = dx::XMVector3Normalize(up);
    auto shown = std::make_shared<float>(0.0f);
    g_needles.push_back([node, normal, up, value, shown](float dt) {
        *shown += (Clamp01(value()) - *shown) * (1.0f - std::exp(-6.0f * dt));
        const float angle = dx::XMConvertToRadians(120.0f - 240.0f * *shown);
        const dx::XMVECTOR y = dx::XMVector3TransformNormal(up, dx::XMMatrixRotationNormal(normal, angle));
        dx::XMMATRIX m = dx::XMMatrixIdentity();
        m.r[0] = dx::XMVector3Cross(normal, y);
        m.r[1] = normal;
        m.r[2] = y;
        const dx::XMFLOAT3 e = EulerDegreesOf(m);
        node->transform.rotation[0] = e.x;
        node->transform.rotation[1] = e.y;
        node->transform.rotation[2] = e.z;
    });
}

void BuildControls() {
    for (int i = 0; i < 4; ++i) {
        Bind(std::string(kInjectorName[i]) + "_Energia", Motion::Slide, 0.0288f,
             [i] { return static_cast<float>(g_s.lever[i]); },
             [i] { SetLever(i, g_s.lever[i] >= 8 ? 0 : g_s.lever[i] + 1); },
             [i](int d) { SetLever(i, g_s.lever[i] + d); });
    }
    Bind("InyAxial_Energia", Motion::Slide, 0.23f, [] { return static_cast<float>(g_s.pilotLever); }, [] { Pilot(); });
    const char* const side[2] = {"Izq", "Der"};
    for (int i = 0; i < 2; ++i) {
        Bind(std::string("Haz_") + side[i] + "_Alineacion", Motion::Stick, 18.0f, [i] { return g_s.ring[i].tiltX; },
             [i] { Steer(i); }, [i](int d) { Nudge(i, d); }, [i] { return g_s.ring[i].tiltZ; });
        Bind(std::string("Haz_") + side[i] + "_Fase", Motion::Turn, kPhaseStep,
             [i] { return static_cast<float>(g_s.ring[i].dial); }, [i] { Tune(i); },
             [i](int d) { Dial(i, g_s.ring[i].dial + d); });
    }
    Bind("Fase3_Paquetes", Motion::Turn, 54.0f, [] { return static_cast<float>(g_s.bunch); },
         [] { Bunches(g_s.bunch + 1); }, [](int d) { Bunches(g_s.bunch + d); });
    Bind("Fase3_Inyectar_Tapa", Motion::Tilt, -100.0f, [] { return g_s.cover ? 1.0f : 0.0f; }, [] { Cover(); });
    Bind("Fase3_Inyectar", Motion::Press, -0.008f, [] { return g_s.press; }, [] { PressInject(); });
    BindNeedle("Fase3_Haz_Aguja", [] { return BeamCurrent(); });
    BindNeedle("Potencia_Fase3_Aguja", [] { return 0.1f * fase2::Split(1) + 0.6f * BeamCurrent(); });
}

void Roll() {
    g_s = Sim{};
    std::uniform_int_distribution<int> notch(2, 6);
    std::uniform_real_distribution<float> orbit(1.2f, 2.5f);
    std::uniform_int_distribution<int> sign(0, 1);
    std::uniform_int_distribution<int> dial(3, 12);
    std::uniform_real_distribution<float> jitter(-8.0f, 8.0f);
    for (int& ideal : g_s.ideal) ideal = notch(g_rng);
    for (Ring& r : g_s.ring) {
        r.h0 = orbit(g_rng) * (sign(g_rng) ? 1.0f : -1.0f);
        r.v0 = orbit(g_rng) * (sign(g_rng) ? 1.0f : -1.0f);
        r.phase0 = -kPhaseStep * dial(g_rng) + jitter(g_rng);
    }
}

Material* WallMaterial() {
    MaterialCache* materials = SceneService::Materials();
    return materials ? materials->GetMutable(glow::HexMaterial()) : nullptr;
}

void ResetShow() {
    for (const Lamp& led : g_leds) {
        auto& list = led.node->runtimeMaterials;
        list.erase(std::remove_if(list.begin(), list.end(),
                                  [&led](const GameObject::RuntimeMaterial& m) { return m.materialName == led.slot; }),
                   list.end());
    }
    if (Material* wall = WallMaterial()) {
        for (int i = 1; i < 8; ++i) wall->userParams[i] = {0.0f, 0.0f, 0.0f, 0.0f};
    }
    fase2::SetDrive(1.0f);
}

void Abort() {
    fase4::Stop();
    if (g_s.seq) {
        EndCinema();
        StartCoroutine(CinematicBars::Hide(), g_owner);
        Views::SetCinematic(false);
        Views::GoTo("Mesa_Encendido");
    }
    ResetShow();
    g_later.clear();
    Roll();
    g_music = kInvalidVoice;
    Log::Info(L"[f3] haz abortado");
}

template <size_t N>
float Curve(const Mark (&keys)[N], float t) {
    if (t <= keys[0].t) return keys[0].v;
    for (size_t i = 1; i < N; ++i) {
        if (t < keys[i].t) {
            return keys[i - 1].v + (keys[i].v - keys[i - 1].v) * (t - keys[i - 1].t) / (keys[i].t - keys[i - 1].t);
        }
    }
    return keys[N - 1].v;
}

bool Dark(float t) { return t >= kSilence && t < kLock; }

float SinceSurge(float t) {
    float since = 1000.0f;
    for (float at : kSurgeAt) {
        if (t >= at) since = t - at;
    }
    return since;
}

float Hit(float since, float fall) {
    if (since < 0.0f || since > 8.0f) return 0.0f;
    return std::exp(-fall * since) * (Settings::ReduceFlashing() ? 0.3f : 1.0f);
}

float Surge(float t) { return Dark(t) ? 0.0f : Hit(SinceSurge(t), 0.9f); }

float Strain(float t) { return Curve(kStrain, t); }

float Unrest(float seed, float t) {
    return 0.5f + 0.25f * std::sin(t * 1.7f + seed * 12.9f) + 0.25f * std::sin(t * 4.3f + seed * 4.1f + std::sin(t * 0.9f + seed));
}

float Supply(float seed, float t) {
    const float strain = Strain(t);
    const float sag = 1.0f - 0.5f * strain * Hit(SinceSurge(t) - 0.12f, 1.3f);
    const float flicker = Settings::ReduceFlashing() ? 0.1f : 0.4f;
    return sag * (1.0f - flicker * strain * Unrest(seed, t * 2.3f));
}

float Share(int side, float t) {
    if (side > 1) return 1.0f;
    const float tug = Smooth((t - 28.8f) / 2.4f) * (1.0f - Smooth((t - 55.2f) / 2.4f));
    const float swing = std::sin(dx::XM_2PI * (t - 28.8f) / 9.6f) * (side == 1 ? -1.0f : 1.0f);
    return 1.0f - 0.24f * tug * (1.0f - swing);
}

float Charge(int side, float t) {
    const int first = side == 1 ? 2 : 0;
    return 0.25f * Smooth((t - kFireAt[first] - 0.9f) / 1.8f) + 0.25f * Smooth((t - kFireAt[first + 1] - 0.9f) / 1.8f) +
           0.3f * Smooth((t - 28.8f) / 19.2f) + 0.2f * Smooth((t - kDrain) / 8.4f);
}

float Drain(float t) { return t >= kDrain && t < kLock ? Clamp01((t - kDrain) / 8.4f) : 0.0f; }

float Armed(float t) { return Smooth((t - kDuckAt) / 3.0f); }

float ShowTime() { return g_s.seq ? g_s.clock : kEnd; }

float Drive() { return g_s.seq || g_s.done ? Curve(kDrive, ShowTime()) : 1.0f; }

int DigitsOf(const std::string& name) {
    size_t end = name.size();
    if (end > 4 && name.compare(end - 4, 4, "_Eje") == 0) end -= 4;
    size_t start = end;
    while (start > 0 && std::isdigit(static_cast<unsigned char>(name[start - 1]))) --start;
    return start < end ? std::stoi(name.substr(start, end - start)) : 0;
}

int InjectorOf(const std::string& name) {
    const char* const heads[6] = {"Inyector_1.", "Inyector_2.", "Inyector_3.", "Inyector_4.", "Inyector_Axial.",
                                  "Inyector_Cenital."};
    for (int i = 0; i < 6; ++i) {
        if (name.rfind(heads[i], 0) == 0) return i;
    }
    return -1;
}

Organ OrganOf(const std::string& n) {
    const auto has = [&n](const char* part) { return n.find(part) != std::string::npos; };
    if (InjectorOf(n) >= 0) return Organ::Injector;
    if (has(".Capsula.")) return Organ::Capsule;
    if (has(".Bobina.")) return Organ::Coil;
    if (has(".PetaloBase.")) return Organ::Petal;
    if (has(".PetaloGuia.")) return Organ::Guide;
    if (has(".Helice")) return Organ::Helix;
    if (has(".Nucleo")) return Organ::Core;
    if (has("Acelerador_Izq.Anillo") || has("Acelerador_Der.Anillo")) return Organ::Ring;
    if (has(".Pala.")) return Organ::Iris;
    if (has(".Tubo.")) return Organ::Barrel;
    if (has(".Deposito.")) return Organ::Tank;
    return Organ::Crown;
}

int SideOf(const std::string& n) {
    const int injector = InjectorOf(n);
    if (injector >= 0) return injector >= 4 ? 2 : injector / 2;
    return n.find("_Der") != std::string::npos || n == "s_Acelerador_47" ? 1 : 0;
}

float& Channel(GameObject& node, Move move) {
    if (move == Move::X) return node.transform.position[0];
    if (move == Move::Z) return node.transform.position[2];
    if (move == Move::Pitch) return node.transform.rotation[0];
    return node.transform.rotation[1];
}

void Collect(GameObject& node) {
    const std::string& n = node.name;
    const auto has = [&n](const char* part) { return n.find(part) != std::string::npos; };
    const bool pivot = n.size() > 4 && n.compare(n.size() - 4, 4, "_Eje") == 0;
    const int injector = InjectorOf(n);
    const Organ organ = OrganOf(n);
    const int side = SideOf(n);
    const int index = DigitsOf(n);
    const auto part = [&](Move move, float amount, float lead) {
        g_parts.push_back({&node, move, amount, kFireAt[injector] - lead, kLeaveAt[injector], Channel(node, move), 0.0f, injector});
    };
    const auto fold = [&](Move move, float amount) { g_folds.push_back({&node, move, amount, side, organ, index, 1.0f}); };
    if (injector >= 0 && injector < 4 && !pivot) {
        if (has(".Brazo.")) part(Move::Z, 0.22f, 2.4f);
        if (has(".Punta")) part(Move::X, 0.34f, 1.5f);
    } else if (injector >= 4 && !pivot) {
        if (has(".Mastil")) part(Move::X, 1.5f, 3.6f);
        if (has(".Petalo.")) part(Move::Z, 1.0f, 2.7f);
        if (has(".Brazo.")) part(Move::Yaw, -28.0f, 2.4f);
        if (has(".Garra.")) part(Move::Yaw, 38.0f, 2.1f);
        if (has(".Canon.1")) part(Move::X, 1.2f, 1.8f);
        if (has(".Pala.")) part(Move::Pitch, -68.0f, 1.5f);
    } else if (injector < 0) {
        if (organ == Organ::Petal && !pivot) fold(Move::Z, 1.35f);
        if (organ == Organ::Guide && !pivot) fold(Move::Z, 1.2f);
        if (organ == Organ::Capsule && !pivot) fold(Move::X, 1.2f);
        if (organ == Organ::Iris && !pivot) fold(Move::Pitch, -68.0f);
        if (organ == Organ::Tank) fold(Move::X, -1.6f);
        if (has(".Tubo.1")) fold(Move::X, 1.6f);
    }
    MaterialCache* materials = SceneService::Materials();
    for (const auto& sub : node.submeshMaterials) {
        const std::string& slot = sub.materialName;
        if (!materials || (slot.rfind("led_", 0) != 0 && slot != "nucleo")) continue;
        const Material* source = materials->GetMutable(L"Assets/Materials/mapa2/" + Utf8ToWide(slot) + L".strmat");
        if (!source) continue;
        g_leds.push_back({&node, slot, source->emissiveColor, side, organ, injector >= 0 ? injector : index});
    }
    for (const auto& child : node.children) {
        if (child) Collect(*child);
    }
}

void UpdateParts(float dt) {
    const float t = g_s.seq || g_s.done ? ShowTime() : 0.0f;
    const float ease = 1.0f - std::exp(-12.0f * dt);
    for (Part& p : g_parts) {
        const float goal = fase4::Running() ? fase4::InjectorReach(p.injector)
                                            : Smooth((t - p.at) / 1.5f) * (1.0f - Smooth((t - p.leave) / 1.8f));
        p.now += (goal - p.now) * ease;
        Channel(*p.node, p.move) = p.base + p.amount * p.now;
    }
}

float Capture(int side, int index, float t) {
    const float i = static_cast<float>(index);
    const float locked = Smooth((t - 38.4f) / 19.2f);
    const float stray = i * 2.4f + 1.8f * std::sin(t * (0.31f + 0.017f * i) + i * 1.9f);
    const float common = 1.1f * t * (side == 1 ? -1.0f : 1.0f) - i * dx::XM_2PI / 16.0f;
    const float wave = 0.5f + 0.5f * std::cos(common + (1.0f - locked) * stray);
    return wave * wave * wave;
}

float Tremor(float seed, float t) {
    const float strain = Strain(t);
    return 0.10f * strain * strain * std::sin(t * 17.0f + seed * 2.1f) * std::sin(t * 6.1f + seed * 0.7f);
}

float OpenLevel(const Fold& f, float t) {
    const float i = static_cast<float>(f.index);
    const float charge = Charge(f.side, t);
    const float first = kFireAt[f.side == 1 ? 2 : 0];
    const float lock = t - kLock;
    const float armed = Armed(t);
    const float shiver = g_s.done ? 0.0f : Tremor(i + 20.0f * static_cast<float>(f.side), t);
    switch (f.organ) {
    case Organ::Petal: {
        if (t < 9.6f) return 1.0f - Smooth((t - 1.2f - 0.35f * i) / 0.9f);
        if (lock >= 0.0f) return Smooth(lock / 0.35f) - std::fabs(shiver);
        const float bloom = Smooth((t - first - 0.9f - 0.12f * i) / 0.8f);
        const float brace = 0.92f - 0.35f * Surge(t);
        return (bloom * brace + shiver) * (1.0f - Smooth((t - kDrain - 0.45f * i) / 0.9f));
    }
    case Organ::Guide:
        if (t < 9.6f) return 1.0f - Smooth((t - 2.4f - 0.3f * i) / 0.8f);
        if (lock >= 0.0f) return 1.0f;
        return Smooth(charge * 10.0f - i);
    case Organ::Capsule: {
        if (t < 9.6f) return 1.0f - Smooth((t - 0.8f - 0.2f * i) / 0.6f);
        if (Dark(t)) return 0.0f;
        const float awake = Smooth((t - first) / 1.2f) * (1.0f - Drain(t));
        const float stroke = 0.35f + 0.55f * Capture(f.side, f.index, t) + shiver;
        return lock >= 0.0f ? stroke + (0.6f - stroke) * armed : awake * stroke;
    }
    case Organ::Iris: {
        if (t < 9.6f) return 1.0f - Smooth((t - 6.0f) / 1.2f);
        if (lock >= 0.0f) {
            const float wide = 0.80f + 0.20f * Hit(lock, 0.6f) + shiver;
            return wide + (1.0f - wide) * armed;
        }
        return Dark(t) ? 0.08f : (0.40f * charge + shiver) * (1.0f - 0.8f * Drain(t));
    }
    case Organ::Barrel: {
        if (t < 9.6f) return 1.0f - Smooth((t - 4.2f) / 2.4f);
        const float reach = Smooth((t - (f.side == 1 ? 52.8f : 48.0f)) / 4.2f);
        if (lock >= 0.0f) return 1.0f - 0.6f * std::exp(-2.0f * lock);
        return reach - 0.12f * Surge(t) * reach;
    }
    default:
        if (t < 9.6f) return 1.0f - Smooth((t - 3.0f) / 1.8f);
        return Smooth((charge - 0.12f * i) / 0.2f);
    }
}

void UpdateFolds(float dt) {
    const bool show = g_s.seq || g_s.done;
    const float t = ShowTime();
    const float ease = 1.0f - std::exp(-(show && t >= kLock ? 22.0f : 12.0f) * dt);
    for (Fold& f : g_folds) {
        float goal = fase4::Running() ? Clamp01(fase4::FoldLevel(f.organ, f.index)) : (show ? Clamp01(OpenLevel(f, t)) : 1.0f);

        if (f.organ == Organ::Capsule)
        {
            goal = finales::CapsuleGoal(f.side, f.index, goal);
        }
        f.now += (goal - f.now) * ease;
        Channel(*f.node, f.move) += f.amount * (f.now - 1.0f);
    }
}

float Depth(const Lamp& led) {
    const float i = static_cast<float>(led.index);
    switch (led.organ) {
    case Organ::Crown: return 0.0f;
    case Organ::Capsule: return 0.10f + 0.012f * i;
    case Organ::Coil: return 0.34f + 0.05f * i;
    case Organ::Petal: return 0.40f + 0.015f * i;
    case Organ::Helix: return 0.62f;
    case Organ::Guide: return 0.62f + 0.012f * i;
    case Organ::Ring: return 0.78f + 0.06f * i;
    case Organ::Core: return 1.0f;
    default: return 0.2f;
    }
}

float ArmedLevel(const Lamp& led) {
    const float i = static_cast<float>(led.index);
    const float idle = Unrest(i + 31.0f * static_cast<float>(led.side), g_clock * 0.35f);
    switch (led.organ) {
    case Organ::Core: return 1.1f + 0.25f * std::sin(g_clock * 1.1f);
    case Organ::Ring: return 0.45f + 0.35f * idle;
    case Organ::Guide: return 0.65f;
    case Organ::Coil: return 0.40f + 0.15f * idle;
    case Organ::Capsule: return 0.12f + 0.55f * Capture(led.side, led.index, 60.0f + g_clock * 0.4f);
    case Organ::Injector: return 0.05f;
    case Organ::Crown: return 0.18f;
    default: return 0.18f + 0.12f * idle;
    }
}

float PlayLevel(const Lamp& led, float t) {
    const float i = static_cast<float>(led.index);
    const float seed = i + 31.0f * static_cast<float>(led.side) + 7.0f * static_cast<float>(led.organ);
    const float supply = Supply(seed, t);
    const float surge = Surge(t);
    if (led.organ == Organ::Injector) {
        const float since = t - kFireAt[led.index];
        if (since < -2.4f) return 0.0f;
        if (since < 0.0f) {
            const float build = 1.0f + since / 2.4f;
            return 1.1f * build * build * (0.7f + 0.3f * Unrest(seed, t * 6.0f));
        }
        const float gone = 1.0f - Smooth((t - kLeaveAt[led.index]) / 0.5f);
        return gone * (0.45f * supply + 2.4f * std::exp(-0.9f * since)) + 0.03f;
    }
    const float charge = Charge(led.side, t);
    const float first = kFireAt[led.side == 1 ? 2 : 0];
    const float awake = Smooth((t - first) / 0.8f);
    const float share = Share(led.side, t);
    switch (led.organ) {
    case Organ::Coil: {
        const float at = kFireAt[(led.side == 1 ? 2 : 0) + led.index / 2] + 0.9f + 0.6f * static_cast<float>(led.index % 2);
        const float since = t - at;
        const float load = 0.45f + 0.65f * charge * share + 0.9f * surge;
        return Smooth(since / 1.2f) * (load * supply + 0.9f * std::exp(-0.8f * std::max(0.0f, since)));
    }
    case Organ::Capsule: return awake * share * supply * (0.12f + (0.7f + 0.7f * charge) * Capture(led.side, led.index, t));
    case Organ::Petal: return awake * share * supply * (0.18f + 0.55f * charge + 0.8f * surge);
    case Organ::Guide: return Smooth(charge * 10.0f - i) * (0.65f * supply + 0.5f * surge);
    case Organ::Helix: return awake * share * (0.25f + 0.9f * charge) * supply;
    case Organ::Ring: return charge * (0.35f + 0.9f * supply + 0.7f * surge);
    case Organ::Core: return charge * charge * (1.3f + 0.5f * surge) * (0.85f + 0.15f * Unrest(seed, t * 3.0f));
    default: return awake * share * supply * (0.16f + 0.5f * surge);
    }
}

float LampLevel(const Lamp& led, float t) {
    if (fase4::Running()) return fase4::LampLevel(led.organ, led.side, led.index, Depth(led));
    if (t < 9.6f) return led.organ == Organ::Injector ? 0.0f : 0.6f * (1.0f - Smooth((t - 1.0f - 5.4f * Depth(led)) / 0.35f));
    if (Dark(t)) return led.organ == Organ::Core ? 0.55f : 0.0f;
    if (t >= kLock) {
        const float lock = t - kLock;
        const float mute = led.organ == Organ::Injector ? 0.06f : PlayLevel(led, t);
        const float level = mute + (led.organ == Organ::Injector ? 0.0f : 1.8f * std::exp(-1.4f * lock));
        return level + (ArmedLevel(led) - level) * Armed(t);
    }
    if (t >= kDrain && led.organ != Organ::Core && led.organ != Organ::Injector) {
        const float edge = Drain(t) - Depth(led);
        const float pass = 1.8f * std::exp(-260.0f * edge * edge);
        return PlayLevel(led, t) * (1.0f - Smooth(edge / 0.05f)) + pass;
    }
    return PlayLevel(led, t);
}

void UpdateLamps() {
    if (!g_s.seq && !g_s.done) return;
    const float t = ShowTime();
    for (const Lamp& led : g_leds) {
        if (Material* m = SceneService::UniqueMaterial(*led.node, led.slot)) {
            const float level = finales::LampLight(led.organ == Organ::Capsule, led.side, led.index, LampLevel(led, t));
            const float peak = std::max(led.glow.x, std::max(led.glow.y, led.glow.z));
            const float hot = 0.75f * Smooth((level - 0.9f) / 1.2f);
            const auto heat = [&](float glow, float white) { return (glow + (peak * white - glow) * hot) * level; };
            m->emissiveColor = {heat(led.glow.x, 1.0f), heat(led.glow.y, 0.78f), heat(led.glow.z, 0.52f)};
            finales::TintLamp(led.organ == Organ::Capsule, led.side, led.index, m->emissiveColor);
        }
    }
}

void UpdateWall() {
    if (!g_s.seq && !g_s.done) return;
    Material* wall = WallMaterial();
    if (!wall) return;
    const float t = ShowTime();
    const float armed = g_s.done ? 1.0f : Armed(t);
    const float lock = t - kLock;
    const bool open = t < 9.6f;
    const bool dark = Dark(t);
    float (&p)[8][4] = reinterpret_cast<float (&)[8][4]>(wall->userParams);
    const auto set = [&p](int row, float x, float y, float z, float w) {
        p[row][0] = x;
        p[row][1] = y;
        p[row][2] = z;
        p[row][3] = w;
    };
    const float live = g_s.done ? g_clock : t;
    const float strain = Strain(t);
    const float after = lock >= 0.0f ? 1.1f * std::exp(-0.28f * lock) : 0.0f;
    const auto heat = [&](int side) {
        if (open || dark) return 0.0f;
        return Charge(side, t) * Share(side, t) * (1.0f - 0.45f * armed) + after;
    };
    const float standby = open ? 0.6f : (dark ? 0.0f : 0.34f + 0.12f * armed);
    set(1, 1.0f, standby, heat(0), heat(1));

    const float reach = open ? 1.05f * (1.0f - Smooth((t - 1.2f) / 6.3f)) : (dark ? 0.0f : 1.1f);
    const float seed = open ? 0.9f * Smooth((t - 6.6f) / 0.6f) : 0.9f * (1.0f - Smooth((t - 9.6f) / 0.3f));
    const float line = g_s.done ? 1.0f : Smooth((t - 81.6f) / 4.2f);
    set(2, reach, Drain(t), seed, line);

    const float flow = g_s.done ? 0.25f * live : 0.5f * t + 0.012f * t * t;
    set(3, flow, live * 0.35f, Curve(kDamage, t), open ? 0.0f : Curve(kShed, t));

    const float since = SinceSurge(t);
    const bool pull = !dark && since < 6.0f && t > 28.8f && lock < 0.0f;
    set(4, pull ? 46.0f - 17.0f * since : -100.0f, pull ? 1.1f * Hit(since, 0.35f) : 0.0f, lock >= 0.0f ? 34.0f * lock : -10.0f,
        lock >= 0.0f ? 2.4f * std::exp(-0.45f * lock) : 0.0f);

    const float flicker = Settings::ReduceFlashing() ? 0.0f : strain * (1.0f - 0.8f * armed);
    set(5, std::fmod(std::floor(live * 9.0f), 512.0f), flicker, Supply(3.0f, t), 0.0f);

    int shot = 0;
    while (shot < 5 && t >= kFireAt[shot + 1]) ++shot;
    const float flown = t - kFireAt[shot];
    const dx::XMFLOAT3 origin = kMuzzle[shot];
    const bool wave = flown >= 0.0f && flown < 4.8f;
    set(6, origin.x, origin.y, origin.z, wave ? 48.0f * (1.0f - std::exp(-0.6f * flown)) : -100.0f);
    set(7, wave ? 1.9f * Hit(flown, 0.5f) : 0.0f, 0.0f, 0.0f, 0.0f);
    const float glow = open ? 0.6f + 0.4f * Smooth((t - 1.0f) / 5.0f) : 1.0f - 0.25f * armed;
    wall->emissiveColor = {glow, glow, glow};
    if (fase4::Running()) fase4::PaintWall(p);
    const float machine = finales::MachineLight();

    if (machine < 1.0f)
    {
        wall->emissiveColor = {glow * machine, glow * machine, glow * machine};
        p[1][1] *= machine;
        p[1][2] *= machine;
        p[1][3] *= machine;
    }
}

void UpdateCamera(float t) {
    Sim& s = g_s;
    while (s.cut < kShotCount && t >= kShots[s.cut].t) {
        const Shot& shot = kShots[s.cut];
        if (shot.box) {
            const float next = s.cut + 1 < kShotCount ? kShots[s.cut + 1].t : kEnd;
            const float span = std::max(0.5f, next - shot.t);
            Views::GoTo(shot.box);
            Views::Dolly({0.0f, 0.0f, shot.eye0.z * span}, span, true);
            if (g_cinema) g_camera->camera->fovYDegrees = g_fov;
        }
        ++s.cut;
    }
    if (s.cut == 0) return;
    const Shot& shot = kShots[s.cut - 1];
    if (shot.box) return;
    const float next = s.cut < kShotCount ? kShots[s.cut].t : kEnd;
    const float u = Clamp01((t - shot.t) / std::max(0.1f, next - shot.t));
    float k = 0.5f * (u + Smooth(u));
    if (shot.t == kLock) k = 1.0f - std::pow(1.0f - u, 4.0f);
    const auto mix = [k](const dx::XMFLOAT3& a, const dx::XMFLOAT3& b) {
        return dx::XMFLOAT3{a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k};
    };
    Views::Pose(mix(shot.eye0, shot.eye1), mix(shot.target0, shot.target1), shot.roll0 + (shot.roll1 - shot.roll0) * k);
    if (g_cinema) g_camera->camera->fovYDegrees = shot.fov0 + (shot.fov1 - shot.fov0) * k;
}

void UpdateLook(float t) {
    if (!g_cinema || g_s.cut == 0) return;
    ColorGrading grade = g_grade;
    grade.enabled = true;
    grade.exposure = g_grade.exposure + Curve(kExposure, t);
    grade.contrast = Curve(kContrast, t);
    grade.saturation = Curve(kSaturation, t);
    g_camera->camera->grade = grade;

    const Shot& shot = kShots[g_s.cut - 1];
    const dx::XMFLOAT3 target = shot.box ? dx::XMFLOAT3{0.0f, kAxisY, 26.0f} : shot.target1;
    const dx::XMFLOAT3 eye = shot.box ? dx::XMFLOAT3{0.0f, -2.0f, 10.0f} : shot.eye0;
    const float heat = t < 9.6f ? 0.0f : Clamp01(Strain(t));
    const dx::XMFLOAT3 cold{0.72f, 0.84f, 1.0f};
    const dx::XMFLOAT3 warm{1.0f, 0.46f + 0.2f * (1.0f - heat), 0.18f + 0.3f * (1.0f - heat)};
    const auto place = [](const Rig& rig, float x, float y, float z) {
        rig.node->transform.position[0] = x;
        rig.node->transform.position[1] = y;
        rig.node->transform.position[2] = z;
    };
    const bool dark = Dark(t);
    const float lock = t - kLock;
    const float key = Curve(kKey, t);
    int front = 0;
    int core = 0;
    for (const Rig& rig : g_rigs) {
        if (!rig.node->light) continue;
        rig.node->active = true;
        if (rig.node->name.rfind("Acel_Nucleo", 0) == 0) {
            const int side = core++;
            place(rig, side == 0 ? -10.4f : 10.4f, kAxisY, 26.0f);
            rig.node->light->color = dx::XMFLOAT3{1.0f, 0.58f, 0.28f};
            const float burst = lock >= 0.0f ? 2.6f * std::exp(-1.1f * lock) : 0.0f;
            const float charge = t < 9.6f ? 0.0f : Charge(side, t);
            const float unrest = 0.8f + 0.2f * Unrest(static_cast<float>(side), t * 3.0f);
            rig.node->light->intensity = rig.intensity * (dark ? 0.25f : charge * (1.1f + 0.9f * Surge(t)) * unrest + burst);
        } else if (front++ == 0) {
            place(rig, target.x - (eye.x - target.x) * 0.35f, target.y + 11.0f, std::min(46.0f, target.z + 7.0f));
            rig.node->light->color = cold;
            rig.node->light->intensity = rig.intensity * key * (lock >= 0.0f ? 1.0f : Supply(5.0f, t));
        } else {
            place(rig, eye.x, eye.y + 5.0f, eye.z);
            rig.node->light->color = cold;
            rig.node->light->intensity = rig.intensity * key * 0.3f;
        }
    }

    float fired[2] = {0.0f, 0.0f};
    for (int i = 0; i < 6; ++i) {
        const float flash = Hit(t - kFireAt[i], 1.6f);
        if (i / 2 != 1) fired[0] = std::max(fired[0], flash);
        if (i >= 2) fired[1] = std::max(fired[1], flash);
    }
    for (const Rig& rig : g_room) {
        const int side = rig.pos.x < -4.0f ? 0 : (rig.pos.x > 4.0f ? 1 : 2);
        const bool low = rig.node->name.rfind("Camara_Abajo", 0) == 0;
        const bool back = rig.node->name.rfind("Camara_Fondo", 0) == 0;
        float level = 0.0f;
        if (t >= 9.6f && !dark) {
            const float load = side == 2 ? 0.6f : Share(side, t);
            const float glare = low ? 0.35f + 0.5f * Surge(t) : (back ? 0.30f + 0.35f * Surge(t) : 0.22f);
            const float supply = Supply(rig.pos.x * 0.3f + rig.pos.y, t);
            const float awake = side == 2 ? Smooth((t - 48.0f) / 4.8f) : Smooth((t - kFireAt[side == 1 ? 2 : 0]) / 1.2f);
            level = awake * load * glare * supply * (1.0f - Drain(t));
            if (side < 2) level += 0.8f * fired[side];
            if (lock >= 0.0f) {
                const float arrive = lock - std::fabs(rig.pos.x) / 40.0f;
                if (arrive >= 0.0f) level += 1.5f * std::exp(-1.2f * arrive);
            }
            level *= 1.0f - 0.85f * Armed(t);
        }
        rig.node->active = level > 0.002f;
        rig.node->light->color = low || back ? warm : cold;
        rig.node->light->intensity = rig.intensity * level;
    }
    for (const Rig& rig : g_desk) {
        const float off = 0.8f + 0.28f * (rig.pos.z + 12.4f);
        const float level = 1.0f - Smooth((t - off) / 0.12f) + 0.35f * Smooth((t - 89.0f) / 2.5f);
        rig.node->light->intensity *= Clamp01(level);
    }
}

void Fire(int k) { Views::Shake(0.012f + 0.005f * static_cast<float>(std::min(k, 4)), 0.9f); }

void Finish() {
    g_s.seq = false;
    g_s.done = true;
    g_s.hint = 8.0f;
    EndCinema();
    StartCoroutine(CinematicBars::Hide(), g_owner);
    Views::SetCinematic(false);
    Views::GoTo("Mesa_Encendido");
    Say("Phase 3 complete: main emitters armed", true);
    Log::Info(L"[f3] fase 3 completa");
}

void UpdateSequence(float dt) {
    Sim& s = g_s;
    if (!s.seq) return;
    if (CinematicSkip::Active() && g_music != kInvalidVoice) {
        AudioService::StopTrack();
        g_music = kInvalidVoice;
    }
    s.clock += dt * CinematicSkip::Rate();
    if (g_music != kInvalidVoice && AudioService::TrackPlaying()) {
        const double track = AudioService::TrackTime();
        if (track >= 0.0) s.clock = static_cast<float>(track);
    }
    const float t = s.clock;
    CinematicBars::Follow(3, t / kEnd);
    UpdateCamera(t);
    UpdateLook(t);
    while (s.line < kLineCount && t >= kLines[s.line].t) {
        const Line& line = kLines[s.line];
        CinematicBars::SetCaption(line.text, line.ok ? UiColor{1.0f, 0.78f, 0.46f, 1.0f} : UiColor{0.84f, 0.90f, 0.96f, 1.0f});
        ++s.line;
    }
    while (s.fired < 6 && t >= kFireAt[s.fired]) {
        Fire(s.fired);
        ++s.fired;
    }
    while (s.surge < 16 && t >= kSurgeAt[s.surge]) {
        if (s.surge >= 4) Views::Shake(0.010f + 0.002f * static_cast<float>(s.surge - 4), 1.1f);
        ++s.surge;
    }
    if (!s.locked && t >= kLock) {
        s.locked = true;
        Views::Shake(0.07f, 1.8f);
    }
    if (!s.ducked && t >= kDuckAt && g_music != kInvalidVoice) {
        AudioService::SetVoiceVolumeDb(g_music, kMusicBackDb, 4.0f);
        s.ducked = true;
    }
    if (t >= kEnd) Finish();
}

std::string PlaceFor(const std::string& boxName) {
    GameObject* box = focusnav::FindBox(boxName);
    if (!box || !box->parent) return std::string();
    const std::string group = box->parent->name;
    const std::string& current = Views::Current();
    if (current == group) return std::string();
    const GameObject* here = focusnav::FindBox(current);
    if (here && here->parent && here->parent->name == group) return std::string();
    return group;
}

std::string BoxLabel(std::string name) {
    for (char& c : name) c = c == '_' ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return name;
}

void DrawGuide(float dt) {
    if (g_toast.left > 0.0f) g_toast.left -= dt;
    if (g_s.hint > 0.0f) g_s.hint -= dt;
    g_place.clear();
    g_targetBox.clear();
    g_targetNode.clear();
    if (!g_s.released || GameFlow::Paused() || GameFlow::Current() != GameFlow::Stage::Playing || Views::Cinematic()) return;
    UiDrawList& ui = UiService::Frame();
    const float right = UiService::Width() - 6.0f;
    float y = SafeArea::Get().top + 7.0f + 2.0f * (chip::kHeight + 4.0f);
    const UiColor gold{1.0f, 0.80f, 0.30f, 1.0f};
    const UiColor green{0.45f, 1.0f, 0.55f, 1.0f};
    if (!g_s.done) {
        std::string orbit;
        for (const Check& c : g_checks) {
            if (!c.ok) {
                g_targetBox = c.box;
                g_targetNode = c.node;
                if (std::string(c.tag) == "ORBIT") orbit = c.hint;
                break;
            }
        }
        if (g_targetBox.empty()) {
            g_targetBox = "Mesa_Encendido";
            g_targetNode = "Fase3_Inyectar";
        }
        g_place = PlaceFor(g_targetBox);
        SetMapButtonGlow(!g_place.empty());
        const std::string& current = Views::Current();
        const GameObject* box = focusnav::FindBox(g_targetBox);
        const std::string group = box && box->parent ? box->parent->name : std::string();
        GameObject* owner = FindByPath(SceneService::MutableRoots(), "Mandos");
        if (owner && !view_travel::Busy()) {
            const GameObject* target = nullptr;
            if (current == g_targetBox) {
                target = Mando(g_targetNode);
            } else if (current == group) {
                target = box;
            }
            if (target) ghost_frame::ShowGuide(*owner, target);
        }
        if (current != g_targetBox && current != group && !group.empty()) {
            const GameObject* here = focusnav::FindBox(current);
            const bool same = here && here->parent && here->parent->name == group;
            const std::vector<std::string>* chain = focusnav::ChainOf(current);
            const bool linked = chain && std::find(chain->begin(), chain->end(), g_targetBox) != chain->end();
            if (same) {
                chip::DrawRight(ui, right, y, (linked ? "ARROWS A / D: " : "SPACE, THEN: ") + BoxLabel(g_targetBox), gold, 0.9f);
                y += chip::kHeight + 4.0f;
            }
        }
        if (!orbit.empty()) {
            chip::DrawRight(ui, right, y, orbit, gold, 0.9f);
            y += chip::kHeight + 4.0f;
        }
        int closed = 0;
        for (const Check& c : g_checks) closed += c.ok ? 1 : 0;
        chip::DrawRight(ui, right, y, "INTERLOCKS " + std::to_string(closed) + "/" + std::to_string(g_checks.size()),
                        AllOk() ? green : gold, 0.8f);
        y += chip::kHeight + 4.0f;
    } else if (g_s.hint > 0.0f) {
        chip::DrawRight(ui, right, y, "PHASE 3 COMPLETE", gold, std::min(1.0f, g_s.hint));
        y += chip::kHeight + 4.0f;
    }
    if (g_toast.left > 0.0f) {
        chip::DrawRight(ui, right, y, g_toast.text, g_toast.good ? green : UiColor{1.0f, 0.45f, 0.35f, 1.0f},
                        std::min(1.0f, g_toast.left));
    }
}

const UiColor kHead{0.45f, 0.85f, 1.0f, 1.0f};
const UiColor kOk{0.45f, 1.0f, 0.55f, 1.0f};
const UiColor kBad{1.0f, 0.4f, 0.32f, 1.0f};
const UiColor kDim{0.62f, 0.7f, 0.78f, 1.0f};
const UiColor kWarn{1.0f, 0.80f, 0.30f, 1.0f};
const UiColor kFrame{0.35f, 0.5f, 0.62f, 1.0f};

void Put(UiDrawList& ui, float x, float y, const std::string& text, const UiColor& color, int scale = 1) {
    ui.AddText(x, y, text, color, scale);
}

void Scope(UiDrawList& ui, float cx, float cy, const Ring& r, bool flying) {
    for (int i = 0; i < 40; ++i) {
        const float a = static_cast<float>(i) * 0.15708f;
        ui.AddRect(UiRect{std::floor(cx + std::cos(a) * 19.0f), std::floor(cy + std::sin(a) * 19.0f), 1.0f, 1.0f}, kFrame);
    }
    const float box = kOrbitTol * 7.0f;
    ui.AddRectOutline(UiRect{cx - box, cy - box, box * 2.0f, box * 2.0f}, kDim, 1.0f);
    if (flying) {
        const float a = g_clock * 14.0f;
        ui.AddRect(UiRect{cx + std::cos(a) * 12.0f, cy + std::sin(a) * 12.0f, 2.0f, 2.0f}, kWarn);
    } else if (g_s.pilot > 0) {
        const bool good = std::fabs(r.seenH) <= kOrbitTol && std::fabs(r.seenV) <= kOrbitTol;
        const UiColor color = good ? kOk : kBad;
        const float px = cx + std::clamp(r.seenH * 7.0f, -18.0f, 18.0f);
        const float py = cy - std::clamp(r.seenV * 7.0f, -18.0f, 18.0f);
        ui.AddRect(UiRect{px - 1.0f, py - 1.0f, 3.0f, 3.0f}, color);
    }
}

void PaintScope(UiDrawList& ui) {
    Put(ui, 4.0f, 2.0f, "PILOT ORBIT", kHead);
    Put(ui, 126.0f, 2.0f, g_s.pilot == 0 ? "NO SHOT" : (g_s.fresh ? "LIVE" : "MODEL"), g_s.fresh ? kOk : kWarn);
    for (int i = 0; i < 2; ++i) {
        const Ring& r = g_s.ring[i];
        Scope(ui, 28.0f + 62.0f * static_cast<float>(i), 33.0f, r, g_s.pilotFlying);
        const float y = 12.0f + 20.0f * static_cast<float>(i);
        const UiColor color = g_s.pilot > 0 ? (RingGood(r) ? kOk : kBad) : kDim;
        Put(ui, 126.0f, y, Format("%d%s X%+.1f Y%+.1f", i + 1, r.vertical ? "V" : "H", r.seenH, r.seenV), color);
        Put(ui, 126.0f, y + 9.0f, Format("PHASE %+.0f", r.seenPhase), color);
    }
}

void PaintInjector(UiDrawList& ui, int i) {
    Put(ui, 4.0f, 2.0f, Format("INJECTOR %s", i == 0 ? "1" : (i == 1 ? "2" : (i == 2 ? "4" : "5"))), kHead);
    Put(ui, 4.0f, 12.0f, Format("%.4f TEV", Energy(i)), Matched(i) ? kOk : kWarn, 2);
    Put(ui, 4.0f, 31.0f, Format("RING %.4f TEV", kRingEnergy), kDim);
    Put(ui, 4.0f, 40.0f, Format("DP/P %+.2f/1000", PerMille(i)), Matched(i) ? kOk : kBad);
    Put(ui, 4.0f, 49.0f, Matched(i) ? "MATCHED" : "OUT OF ACCEPTANCE", Matched(i) ? kOk : kBad);
}

void PaintPilot(UiDrawList& ui) {
    Put(ui, 4.0f, 2.0f, "AXIAL PILOT", kHead);
    Put(ui, 4.0f, 12.0f, g_s.pilotFlying ? "IN FLIGHT" : (g_s.permit ? "READY" : "BLOCKED"), g_s.permit ? kOk : kBad, 2);
    Put(ui, 4.0f, 31.0f, Format("SHOTS %d", g_s.pilot), kDim);
    Put(ui, 4.0f, 40.0f, "1 BUNCH  SAFE", kDim);
    Put(ui, 4.0f, 49.0f, "PULL LEVER TO FIRE", g_s.permit ? kWarn : kDim);
}

void PaintNext(UiDrawList& ui) {
    Put(ui, 4.0f, 2.0f, "PHASE 3  INJECTION", kHead);
    if (g_s.done) {
        Put(ui, 4.0f, 18.0f, "BEAMS STORED", kOk, 2);
        return;
    }
    std::string text = "PRESS INJECT";
    for (const Check& c : g_checks) {
        if (!c.ok) {
            text = c.hint;
            break;
        }
    }
    std::string row;
    float y = 14.0f;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find(' ', start);
        if (end == std::string::npos) end = text.size();
        const std::string word = text.substr(start, end - start);
        const std::string next = row.empty() ? word : row + " " + word;
        if (!row.empty() && MeasureTextWidth(next, 1) > 172) {
            Put(ui, 4.0f, y, row, kWarn);
            y += 9.0f;
            row = word;
        } else {
            row = next;
        }
        start = end + 1;
    }
    Put(ui, 4.0f, y, row, kWarn);
}

void PaintChain(UiDrawList& ui) {
    Put(ui, 4.0f, 2.0f, "BEAM INTERLOCKS", kHead);
    for (size_t i = 0; i < g_checks.size(); ++i) {
        const float x = 4.0f + 44.0f * static_cast<float>(i % 4);
        const float y = 12.0f + 9.0f * static_cast<float>(i / 4);
        const bool ok = g_checks[i].ok || g_s.seq || g_s.done;
        Put(ui, x, y, g_checks[i].tag, ok ? kOk : kBad);
    }
}

void PaintBudget(UiDrawList& ui) {
    const float stored = kBunches[g_s.bunch] * kMegaJoulesPerBunch;
    Put(ui, 4.0f, 2.0f, "BEAM BUDGET", kHead);
    Put(ui, 4.0f, 12.0f, Format("BUNCHES %d", kBunches[g_s.bunch]), kBunches[g_s.bunch] == 1380 ? kOk : kWarn);
    Put(ui, 4.0f, 21.0f, Format("STORED %.0f MJ / %.0f", stored, kDumpLimit), stored > kDumpLimit ? kBad : kDim);
    Put(ui, 4.0f, 30.0f, "LUMI NEEDS 1200+", kDim);
    Put(ui, 4.0f, 39.0f, Format("BANK %d%%  BUS %.3f", static_cast<int>(fase2::Bank() * 100.0f), fase2::BusVoltage()),
        fase2::Bank() >= 0.95f ? kOk : kWarn);
}

void DrawScreens() {
    if (!g_s.released) return;
    for (int i = 0; i < 4; ++i) {
        const std::string name = std::string("Pantalla_") + kInjectorName[i];
        if (UiDrawList* ui = pantallas::Claim(name.c_str())) PaintInjector(*ui, i);
    }
    if (UiDrawList* ui = pantallas::Claim("Pantalla_InyAxial")) PaintPilot(*ui);
    if (g_s.done) return;
    if (UiDrawList* ui = pantallas::Claim("Pantalla_Colision")) PaintScope(*ui);
    if (UiDrawList* ui = pantallas::Claim("Monitor1")) PaintNext(*ui);
    if (UiDrawList* ui = pantallas::Claim("Monitor4")) PaintChain(*ui);
    if (UiDrawList* ui = pantallas::Claim("Monitor5")) PaintBudget(*ui);
}

}

namespace anomaly::fase3 {

bool Owns(const std::string& name) {
    for (const char* owned : kOwned) {
        if (name == owned) return true;
    }
    return false;
}

void Init() {
    Shutdown();
    g_rng.seed(std::random_device{}());
    Roll();
    g_clock = 0.0f;
    g_toast = Toast{};
    g_music = kInvalidVoice;
    g_owner = FindByPath(SceneService::MutableRoots(), "Mandos");
    if (GameObject* lights = FindByPath(SceneService::MutableRoots(), "Luces")) {
        for (const auto& child : lights->children) {
            if (!child || !child->light) continue;
            const Rig rig{child.get(), child->light->intensity,
                          dx::XMFLOAT3{child->transform.position[0], child->transform.position[1],
                                       child->transform.position[2]},
                          child->light->color};
            if (child->name.rfind("Acel_", 0) == 0) g_rigs.push_back(rig);
            if (child->name.rfind("Camara_", 0) == 0) g_room.push_back(rig);
            if (child->name.rfind("Control_", 0) == 0) g_desk.push_back(rig);
        }
    }
    if (GameObject* machine = FindByPath(SceneService::MutableRoots(), "Maquina")) Collect(*machine);
    for (const char* wall : {"Mapa/Acelerador/s_Acelerador_08", "Mapa/Acelerador/s_Acelerador_47"}) {
        if (GameObject* node = FindByPath(SceneService::MutableRoots(), wall)) Collect(*node);
    }
    BuildControls();
    sfxfile::Load("Fase3/piloto");
    g_ready = true;
    Log::Info(L"[f3] fase 3 lista: " + std::to_wstring(g_controls.size()) + L" mandos, " +
              std::to_wstring(g_leds.size()) + L" luces, " + std::to_wstring(g_folds.size()) + L" piezas");
}

void Update(float dt) {
    if (!g_ready || GameFlow::Paused()) return;
    g_clock += dt;
    if (g_s.released && !fase2::Done()) Abort();
    if (!g_s.released && fase2::Done()) {
        fase2::Release();
        g_s.released = true;
        g_s.kickBase = fase2::Kicks();
        g_s.rearmSeen = fase2::Rearms();
        Say("Ramp complete: the capacitor bank is spent", true);
    }
    g_active = GameFlow::Current() == GameFlow::Stage::Playing && !Views::Cinematic() && !view_travel::Busy() &&
               focusnav::FindBox(Views::Current()) != nullptr;

    for (size_t i = 0; i < g_later.size();) {
        if (g_clock >= g_later[i].at) {
            auto run = std::move(g_later[i].run);
            g_later.erase(g_later.begin() + static_cast<std::ptrdiff_t>(i));
            run();
        } else {
            ++i;
        }
    }

    if (g_s.released && !g_s.seq && !g_s.done) {
        const int presses = fase2::Rearms();
        if (presses != g_s.rearmSeen) {
            g_s.rearmSeen = presses;
            g_s.permit = PermitBase();
            Say(g_s.permit ? "Beam permit granted" : "Beam permit refused", g_s.permit);
        } else if (g_s.permit && !PermitBase()) {
            g_s.permit = false;
            g_s.fresh = false;
            g_s.pilotFlying = false;
            Beep(true);
            Say("Beam permit lost", false);
        }
    }

    fase2::SetBeamHeat(g_s.released ? (fase2::Split(1) > 0 ? 0.025f : 0.0f) + 0.03f * BeamCurrent() : 0.0f);
    UpdateSequence(dt);
    if (g_s.released) g_checks = BuildChecks();
    UpdateParts(dt);
    UpdateFolds(dt);
    UpdateLamps();
    UpdateWall();
    fase2::SetDrive(Drive());
    for (const auto& control : g_controls) control->Animate(dt);
    for (const auto& needle : g_needles) needle(dt);
    DrawScreens();
    DrawGuide(dt);
}
void Shutdown() {
    if (g_s.seq) Views::SetCinematic(false);
    EndCinema();
    ResetShow();
    for (const auto& tagged : g_tagged) {
        GameWorld::Unregister(tagged.first);
        if (tagged.second) {
            auto& list = tagged.first->scripts;
            list.erase(std::remove(list.begin(), list.end(), std::string(kTag)), list.end());
        }
    }
    for (const Part& p : g_parts) Channel(*p.node, p.move) = p.base;
    g_tagged.clear();
    g_controls.clear();
    g_needles.clear();
    g_parts.clear();
    g_folds.clear();
    g_leds.clear();
    g_rigs.clear();
    g_room.clear();
    g_desk.clear();
    g_later.clear();
    g_checks.clear();
    g_place.clear();
    g_s = Sim{};
    g_ready = false;
}
bool Done() { return g_s.done; }

const std::string& GuidePlace() { return g_place; }

void SolveOrbit() {
    for (Ring& r : g_s.ring) {
        r.ch = static_cast<int>(std::lround(r.h0 / kOrbitStep));
        r.cv = static_cast<int>(std::lround(r.v0 / kOrbitStep));
        for (int i = 0; i < 6; ++i) {
            r.ch = static_cast<int>(std::lround((r.h0 + kCoupling * r.cv) / kOrbitStep));
            r.cv = static_cast<int>(std::lround((r.v0 + kCoupling * r.ch) / kOrbitStep));
        }
        r.dial = (static_cast<int>(std::lround(-r.phase0 / kPhaseStep)) + 16) % 16;
        r.seenH = TrueH(r);
        r.seenV = TrueV(r);
        r.seenPhase = TruePhase(r);
    }
    g_s.fresh = true;
    ++g_s.pilot;
}

bool SkipPhase() {
    if (!g_ready || !g_s.released || g_s.done) return false;
    Sim& s = g_s;
    fase1::Settle();
    fase2::ForceBeamPower();
    for (int i = 0; i < 4; ++i) s.lever[i] = s.ideal[i];
    SolveOrbit();
    s.bunch = 3;
    s.cover = true;
    s.permit = true;
    s.pilotFlying = false;
    s.press = 0.0f;
    g_later.clear();
    AudioService::StopTrack();
    g_music = kInvalidVoice;
    RegisterBox("Mesa_Encendido");
    Finish();
    Log::Info(L"[f3] fase 3 saltada");
    return true;
}

void Notify(const std::string& text, bool good) { Say(text, good); }

int WorstInjector() {
    for (int i = 0; i < 4; ++i) {
        if (!Matched(i)) return i;
    }
    return -1;
}

void MatchInjectors() {
    for (int i = 0; i < 4; ++i) {
        g_s.lever[i] = g_s.ideal[i];
    }
}

void Attach(const std::string& name, Motion motion, float unit, std::function<float()> show, std::function<void()> click) {
    Bind(name, motion, unit, show, click);
}

void AttachNeedle(const std::string& name, std::function<float()> value) {
    BindNeedle(name, value);
}

float Imbalance() {
    
    float push = 0.0f;
    for (int i = 0; i < 4; ++i) push += static_cast<float>(g_s.lever[i] - g_s.ideal[i]) * (i < 2 ? 1.0f : -1.0f);
    return std::clamp(0.17f * push, -1.2f, 1.2f);
}
bool SkipStep() {
    if (!g_ready || !g_s.released || g_s.seq || g_s.done) return false;
    const Check* failing = nullptr;
    for (const Check& c : g_checks) {
        if (!c.ok) {
            failing = &c;
            break;
        }
    }
    if (!failing) {
        PressInject();
        return true;
    }
    const std::string tag = failing->tag;
    if (tag == "PERMIT") {
        g_s.permit = PermitBase();
    } else if (tag == "CRYO") {
        fase1::SetPumpFlow(2, 3);
        fase1::SetPumpFlow(3, 3);
        fase1::Hurry(40.0f, 8.0f);
    } else if (tag == "ENERGY") {
        for (int i = 0; i < 4; ++i) g_s.lever[i] = g_s.ideal[i];
    } else if (tag == "ORBIT") {
        SolveOrbit();
    } else if (tag == "FILL") {
        g_s.bunch = 3;
    } else if (tag == "COVER") {
        g_s.cover = true;
    } else {
        fase2::ForceBeamPower();
    }
    Say("Skipped: " + tag, true);
    return true;
}

}

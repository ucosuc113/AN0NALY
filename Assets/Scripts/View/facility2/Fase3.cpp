#include "Fase3.h"
#include "Fase1.h"
#include "Fase2.h"
#include "FocusNav.h"
#include "Chip.h"
#include "Pantallas.h"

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

namespace {

constexpr const char* kTag = "MandoFase3";
constexpr const wchar_t* kMusicPath = L"Assets/Audio/Instalacion2/05_fase2_confinamiento.ogg";
constexpr float kMusicDb = -7.0f;
constexpr float kMusicBackDb = -22.0f;
constexpr float kSilence = 66.6f;
constexpr float kLock = 67.2f;
constexpr float kDuckAt = 86.4f;
constexpr float kEnd = 92.0f;
constexpr float kAxisY = -4.5f;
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
    bool silent = false;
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

constexpr Shot kShots[] = {
    Box(0.0f, "Mesa_Encendido", 0.05f),
    Box(4.8f, "Potencia_Pantalla", 0.04f),
    {9.6f, nullptr, {-26.0f, 3.0f, 7.0f}, {-29.0f, 4.0f, 8.5f}, {-35.0f, 5.0f, 13.0f}, {-35.0f, 4.0f, 14.0f}, 44.0f, 36.0f, -6.0f, -2.0f},
    {14.4f, nullptr, {-24.0f, 1.0f, 30.0f}, {-27.0f, 2.5f, 33.0f}, {-35.0f, 5.0f, 39.0f}, {-34.0f, 4.0f, 38.0f}, 44.0f, 36.0f, 6.0f, 2.0f},
    {19.2f, nullptr, {24.0f, 1.0f, 30.0f}, {27.0f, 2.5f, 33.0f}, {35.0f, 5.0f, 39.0f}, {34.0f, 4.0f, 38.0f}, 44.0f, 36.0f, -6.0f, -2.0f},
    {24.0f, nullptr, {26.0f, 3.0f, 7.0f}, {29.0f, 4.0f, 8.5f}, {35.0f, 5.0f, 13.0f}, {35.0f, 4.0f, 14.0f}, 44.0f, 36.0f, 6.0f, 2.0f},
    {28.8f, nullptr, {7.0f, -12.0f, 14.0f}, {4.0f, -15.0f, 17.0f}, {0.0f, -23.0f, 26.0f}, {0.0f, -20.0f, 26.0f}, 50.0f, 42.0f, 0.0f, 7.0f},
    {33.6f, nullptr, {-7.0f, 4.0f, 13.0f}, {-4.0f, 7.0f, 16.0f}, {0.0f, 15.0f, 26.0f}, {0.0f, 11.0f, 26.0f}, 50.0f, 42.0f, 0.0f, -7.0f},
    {38.4f, nullptr, {-22.0f, -2.0f, 16.0f}, {-10.0f, -2.5f, 16.5f}, {-12.0f, -4.5f, 26.0f}, {0.0f, -4.5f, 26.0f}, 50.0f, 46.0f, 4.0f, 0.0f},
    {43.2f, nullptr, {22.0f, -7.0f, 16.0f}, {10.0f, -6.5f, 16.5f}, {12.0f, -4.5f, 26.0f}, {0.0f, -4.5f, 26.0f}, 50.0f, 46.0f, -4.0f, 0.0f},
    {48.0f, nullptr, {-3.0f, -1.0f, 16.0f}, {-7.0f, -2.5f, 19.0f}, {-13.0f, -4.5f, 26.0f}, {-13.0f, -4.5f, 26.0f}, 42.0f, 33.0f, 0.0f, -5.0f},
    {52.8f, nullptr, {3.0f, -7.5f, 16.0f}, {7.0f, -6.0f, 19.0f}, {13.0f, -4.5f, 26.0f}, {13.0f, -4.5f, 26.0f}, 42.0f, 33.0f, 0.0f, 5.0f},
    {57.6f, nullptr, {0.0f, -8.0f, 6.0f}, {0.0f, -5.0f, 12.0f}, {0.0f, -3.5f, 30.0f}, {0.0f, -4.5f, 26.0f}, 64.0f, 52.0f, 0.0f, 0.0f},
    {62.4f, nullptr, {0.0f, 0.5f, 6.0f}, {0.0f, -2.0f, 10.0f}, {0.0f, -4.5f, 26.0f}, {0.0f, -4.5f, 26.0f}, 62.0f, 52.0f, 0.0f, 0.0f},
    {67.2f, nullptr, {-30.0f, -1.0f, 15.0f}, {-8.0f, 0.0f, 6.0f}, {-14.0f, -4.5f, 26.0f}, {0.0f, -4.5f, 26.0f}, 42.0f, 68.0f, -8.0f, 0.0f},
    {72.0f, nullptr, {30.0f, -1.0f, 17.0f}, {14.0f, -2.0f, 17.0f}, {20.0f, -4.5f, 26.0f}, {4.0f, -4.5f, 26.0f}, 44.0f, 40.0f, 8.0f, 2.0f},
    {76.8f, nullptr, {-14.0f, -4.5f, 18.0f}, {14.0f, -4.5f, 18.0f}, {-4.0f, -4.5f, 26.0f}, {24.0f, -4.5f, 26.0f}, 54.0f, 46.0f, -6.0f, 6.0f},
    {81.6f, nullptr, {-20.0f, 1.5f, 13.0f}, {-12.0f, 0.5f, 10.0f}, {0.0f, -4.5f, 26.0f}, {0.0f, -4.5f, 26.0f}, 46.0f, 56.0f, 3.0f, 0.0f},
    Box(86.4f, "Monitor3", 0.03f),
    Box(89.4f, "Mesa_Encendido", 0.035f),
};
constexpr size_t kShotCount = sizeof(kShots) / sizeof(kShots[0]);
const char* const kShotBoxes[] = {"Mesa_Encendido", "Potencia_Pantalla", "Monitor3"};

struct Line {
    float t;
    const char* text;
    bool ok;
};

constexpr Line kLines[] = {
    {0.8f, "PHASE 03 // BEAM INJECTION", false},
    {9.6f, "INJECTOR 1 // 7.002 TEV", false},
    {14.4f, "INJECTOR 2 // 7.002 TEV", false},
    {19.2f, "INJECTOR 4 // 7.002 TEV", false},
    {24.0f, "INJECTOR 5 // 7.002 TEV", false},
    {28.8f, "AXIAL REFERENCE LOCKED", false},
    {38.4f, "FILLING BOTH RINGS", false},
    {48.0f, "RADIO-FREQUENCY CAPTURE", false},
    {57.6f, "BUNCH TRAINS CLOSING", false},
    {66.6f, "", false},
    {67.2f, "BOTH BEAMS CAPTURED", true},
    {76.8f, "1380 BUNCHES PER BEAM // STABLE ORBIT", true},
};
constexpr size_t kLineCount = sizeof(kLines) / sizeof(kLines[0]);
constexpr float kFireAt[5] = {9.6f, 14.4f, 19.2f, 24.0f, 28.8f};

enum class Motion { Turn, Tilt, Slide, Press, Stick };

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
    float base;
    float now;
};

struct Lamp {
    GameObject* node;
    std::string slot;
    dx::XMFLOAT3 glow;
    float along;
    bool upper;
    int injector;
};

struct Rig {
    GameObject* node;
    float intensity;
    dx::XMFLOAT3 pos;
};

Sim g_s;
std::vector<Check> g_checks;
std::vector<Later> g_later;
std::vector<std::unique_ptr<Control>> g_controls;
std::vector<std::pair<GameObject*, bool>> g_tagged;
std::vector<std::function<void(float)>> g_needles;
std::vector<Part> g_parts;
std::vector<Lamp> g_leds;
std::vector<Rig> g_rigs;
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

bool RingGood(const Ring& r) {
    return std::fabs(r.seenH) <= kOrbitTol && std::fabs(r.seenV) <= kOrbitTol && std::fabs(r.seenPhase) <= kPhaseTol;
}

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
    add(g_s.permit, "PERMIT", "Rearm to grant the beam permit", "Mesa_Potencia", "Mesa_Rearme");
    add(CryoMargin(), "CRYO", "Pumps 3 and 4 at mark 3 or more, below 2.15 K", "Mesa_Refri", "Mesa_Bomba3_Caudal");
    int wrong = 0;
    while (wrong < 3 && Matched(wrong)) ++wrong;
    const std::string injector = kInjectorName[wrong];
    list.push_back({MatchedCount() == 4, "ENERGY", "Match every injector to the ring momentum", "Pantalla_" + injector,
                    injector + "_Energia"});
    std::string orbitNode = "InyAxial_Energia";
    std::string orbitBox = "Pantalla_InyAxial";
    if (g_s.fresh) {
        for (int i = 0; i < 2; ++i) {
            const Ring& r = g_s.ring[i];
            if (RingGood(r)) continue;
            const char* side = i == 0 ? "Izq" : "Der";
            const bool phase = std::fabs(r.seenH) <= kOrbitTol && std::fabs(r.seenV) <= kOrbitTol;
            orbitNode = std::string("Haz_") + side + (phase ? "_Fase" : "_Alineacion");
            orbitBox = "Mesa_Encendido";
            break;
        }
    }
    list.push_back({OrbitVerified(), "ORBIT", "Fire a pilot, correct both beams, fire again", orbitBox, orbitNode});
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
    if (!Gate()) return;
    v = std::clamp(v, 0, 8);
    if (v == g_s.lever[i]) return;
    sfxfile::Play(v > g_s.lever[i] ? "palanca_sube" : "palanca_baja", -6.0f);
    g_s.lever[i] = v;
    if (Matched(i)) sfxfile::Play("luz_tablero", -10.0f);
}

void Nudge(int i, int direction) {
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
    sfxfile::Play("boton_pulsa", -10.0f);
}

void Plane(int i) {
    if (!Gate()) return;
    g_s.ring[i].vertical = !g_s.ring[i].vertical;
    sfxfile::Play("interruptor_on", -10.0f);
    Say(std::string(i == 0 ? "Beam 1" : "Beam 2") + (g_s.ring[i].vertical ? " stick: vertical" : " stick: horizontal"), true);
}

void Dial(int i, int v) {
    if (!Gate()) return;
    g_s.ring[i].dial = (v + 16) % 16;
    g_s.fresh = false;
    sfxfile::Play("boton_pulsa", -8.0f);
}

void Bunches(int v) {
    if (!Gate()) return;
    g_s.bunch = (v + 5) % 5;
    sfxfile::Play("boton_pulsa", -8.0f);
    if (kBunches[g_s.bunch] * kMegaJoulesPerBunch > kDumpLimit) {
        Beep(false);
        Say("Stored energy exceeds the dump absorber", false);
    }
}

void Pilot() {
    if (!Gate()) return;
    if (g_s.pilotFlying) return;
    g_s.pilotLever = 1;
    After(0.3f, [] { g_s.pilotLever = 0; });
    sfxfile::Play("palanca_sube", -5.0f);
    if (!g_s.permit) {
        Beep(true);
        Say("No beam permit: the dump is not ready", false);
        return;
    }
    g_s.pilotFlying = true;
    g_s.fresh = false;
    Sfx::Play("laser_rise", -14.0f);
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
        Sfx::Play("spark", -8.0f);
        Say(OrbitVerified() ? "Pilot: both orbits closed and captured" : "Pilot: read the scope and correct",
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
    for (const Rig& rig : g_rigs) {
        rig.node->transform.position[0] = rig.pos.x;
        rig.node->transform.position[1] = rig.pos.y;
        rig.node->transform.position[2] = rig.pos.z;
        if (rig.node->light) rig.node->light->intensity = rig.intensity;
    }
    for (const Lamp& led : g_leds) {
        auto& list = led.node->runtimeMaterials;
        list.erase(std::remove_if(list.begin(), list.end(),
                                  [&led](const GameObject::RuntimeMaterial& m) { return m.materialName == led.slot; }),
                   list.end());
    }
}

void StartSequence() {
    Sim& s = g_s;
    s.seq = true;
    s.clock = 0.0f;
    s.cut = 0;
    s.line = 0;
    s.fired = 0;
    s.silent = false;
    s.locked = false;
    s.ducked = false;
    for (const char* box : kShotBoxes) RegisterBox(box);
    g_camera = FindActiveCamera(SceneService::MutableRoots());
    if (g_camera && g_camera->camera) {
        g_fov = g_camera->camera->fovYDegrees;
        g_grade = g_camera->camera->grade;
        g_cinema = true;
    }
    Views::SetCinematic(true);
    StartCoroutine(CinematicBars::Show(), g_owner);
    Sfx::Play("lights_boom", -8.0f);
    g_music = AudioService::PlayTrackFile(ProjectFile(kMusicPath), kMusicDb, false);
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
             [i] { Plane(i); }, [i](int d) { Nudge(i, d); }, [i] { return g_s.ring[i].tiltZ; });
        Bind(std::string("Haz_") + side[i] + "_Fase", Motion::Turn, kPhaseStep,
             [i] { return static_cast<float>(g_s.ring[i].dial); }, [i] { Dial(i, g_s.ring[i].dial + 1); },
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

void Abort() {
    if (g_s.seq) {
        EndCinema();
        StartCoroutine(CinematicBars::Hide(), g_owner);
        Views::SetCinematic(false);
        Views::GoTo("Mesa_Encendido");
    }
    g_later.clear();
    Roll();
    g_music = kInvalidVoice;
    Log::Info(L"[f3] haz abortado");
}

int InjectorOf(const std::string& name) {
    if (name.rfind("Inyector_1.", 0) == 0) return 0;
    if (name.rfind("Inyector_2.", 0) == 0) return 1;
    if (name.rfind("Inyector_3.", 0) == 0) return 2;
    if (name.rfind("Inyector_4.", 0) == 0) return 3;
    if (name.rfind("Inyector_Axial.", 0) == 0 || name.rfind("Inyector_Cenital.", 0) == 0) return 4;
    return -1;
}

void AddPart(GameObject& node, Move move, float amount, float at) {
    float base = 0.0f;
    if (move == Move::X) base = node.transform.position[0];
    if (move == Move::Z) base = node.transform.position[2];
    if (move == Move::Pitch) base = node.transform.rotation[0];
    if (move == Move::Yaw) base = node.transform.rotation[1];
    g_parts.push_back({&node, move, amount, at, base, 0.0f});
}

void Collect(GameObject& node) {
    const std::string& n = node.name;
    const auto has = [&n](const char* part) { return n.find(part) != std::string::npos; };
    const bool pivot = n.size() > 4 && n.compare(n.size() - 4, 4, "_Eje") == 0;
    const int injector = InjectorOf(n);
    if (injector >= 0 && !pivot) {
        const float at = kFireAt[injector] - 2.4f;
        if (injector < 4) {
            if (has(".Brazo.")) AddPart(node, Move::Z, 0.22f, at);
            if (has(".Punta")) AddPart(node, Move::X, 0.34f, at + 1.2f);
        } else {
            if (has(".Mastil")) AddPart(node, Move::X, 1.5f, at - 2.4f);
            if (has(".Brazo.")) AddPart(node, Move::Yaw, 28.0f, at);
            if (has(".Garra.")) AddPart(node, Move::Yaw, -38.0f, at + 0.6f);
            if (has(".Petalo.")) AddPart(node, Move::Z, 1.0f, at + 1.2f);
            if (has(".Canon.1")) AddPart(node, Move::X, 1.2f, at + 1.2f);
            if (has(".Pala.")) AddPart(node, Move::Pitch, 68.0f, at + 1.8f);
        }
    }
    MaterialCache* materials = SceneService::Materials();
    for (const auto& sub : node.submeshMaterials) {
        if (!materials || sub.materialName.rfind("led_", 0) != 0) continue;
        dx::XMFLOAT3 lo{}, hi{};
        const Material* source =
            materials->GetMutable(L"Assets/Materials/mapa2/" + Utf8ToWide(sub.materialName) + L".strmat");
        if (!source || !SubtreeBoundsWorld(node, lo, hi)) continue;
        const float x = 0.5f * (lo.x + hi.x);
        const float y = 0.5f * (lo.y + hi.y);
        g_leds.push_back({&node, sub.materialName, source->emissiveColor, Clamp01((x + 42.0f) / 84.0f), y > kAxisY, injector});
    }
    for (const auto& child : node.children) {
        if (child) Collect(*child);
    }
}

void UpdateParts(float dt) {
    const float t = g_s.seq ? g_s.clock : (g_s.done ? kEnd : 0.0f);
    const float ease = 1.0f - std::exp(-12.0f * dt);
    for (Part& p : g_parts) {
        const float goal = Smooth((t - p.at) / 2.4f);
        p.now += (goal - p.now) * ease;
        const float value = p.base + p.amount * p.now;
        if (p.move == Move::X) p.node->transform.position[0] = value;
        if (p.move == Move::Z) p.node->transform.position[2] = value;
        if (p.move == Move::Pitch) p.node->transform.rotation[0] = value;
        if (p.move == Move::Yaw) p.node->transform.rotation[1] = value;
    }
}

float LampLevel(const Lamp& led, float t) {
    if (t >= kSilence && t < kLock) return 0.0f;
    if (led.injector >= 0) {
        const float since = t - kFireAt[led.injector];
        if (since < -2.4f) return 0.1f;
        if (since < 0.0f) return 0.1f + 0.9f * Smooth(1.0f + since / 2.4f);
        if (t >= kLock) return 1.0f;
        return 0.5f + 1.5f * std::exp(-5.0f * Frac(since / 0.6f));
    }
    if (t < kFireAt[0]) return 0.15f;
    const float run = led.upper ? led.along : 1.0f - led.along;
    if (t >= kLock) {
        const float snap = 1.8f * std::exp(-2.2f * (t - kLock));
        return 0.35f + snap + 1.5f * std::exp(-7.0f * Frac((t - kLock) / 0.6f - run * 4.0f));
    }
    const float fill = Smooth((t - kFireAt[0]) / (48.0f - kFireAt[0]));
    const float packets = t < 48.0f ? 1.0f : 4.0f;
    float cycles = (t - kFireAt[0]) / 1.2f;
    if (t >= 57.6f) cycles += 0.09f * (t - 57.6f) * (t - 57.6f);
    return 0.1f + (0.4f + 1.5f * fill) * std::exp(-7.0f * Frac(cycles - run * packets));
}

void UpdateLamps() {
    if (!g_s.seq) return;
    for (const Lamp& led : g_leds) {
        if (Material* m = SceneService::UniqueMaterial(*led.node, led.slot)) {
            const float level = LampLevel(led, g_s.clock);
            m->emissiveColor = {led.glow.x * level, led.glow.y * level, led.glow.z * level};
        }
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
    const bool dark = t >= kSilence && t < kLock;
    ColorGrading grade = g_grade;
    grade.enabled = true;
    grade.exposure = g_grade.exposure + (dark ? -0.9f : (t < 9.6f ? -0.3f : (t < kDuckAt ? 0.3f : 0.0f)));
    grade.contrast = t < kDuckAt ? 1.14f : 1.0f;
    grade.saturation = dark ? 0.55f : (t >= kLock && t < kDuckAt ? 1.2f : 0.95f);
    g_camera->camera->grade = grade;
    const Shot& shot = kShots[g_s.cut - 1];
    const dx::XMFLOAT3 target = shot.box ? dx::XMFLOAT3{0.0f, kAxisY, 26.0f} : shot.target0;
    const dx::XMFLOAT3 eye = shot.box ? dx::XMFLOAT3{0.0f, -2.0f, 10.0f} : shot.eye0;
    int index = 0;
    for (const Rig& rig : g_rigs) {
        if (!rig.node->light) continue;
        const bool core = rig.node->name.rfind("Acel_Nucleo", 0) == 0;
        if (!core) {
            const float k = index++ == 0 ? 0.3f : 0.7f;
            rig.node->transform.position[0] = eye.x + (target.x - eye.x) * k;
            rig.node->transform.position[1] = eye.y + (target.y - eye.y) * k + 4.0f;
            rig.node->transform.position[2] = eye.z + (target.z - eye.z) * k;
        }
        const float level = dark ? 0.0f : (t < 9.6f ? 0.3f : 1.2f + 0.6f * BeamCurrent());
        rig.node->light->intensity = rig.intensity * level;
    }
}

void Fire(int k) {
    Sfx::Play("lights_boom", -9.0f + static_cast<float>(k));
    Sfx::Play("plasma_ignite", -10.0f + static_cast<float>(k));
    Sfx::Play("metal_groan", -14.0f);
    sfxfile::Play("luz_tablero", -4.0f);
    Views::Shake(0.012f + 0.006f * static_cast<float>(k), 0.9f);
}

void Finish() {
    g_s.seq = false;
    g_s.done = true;
    g_s.hint = 8.0f;
    EndCinema();
    StartCoroutine(CinematicBars::Hide(), g_owner);
    Views::SetCinematic(false);
    Views::GoTo("Mesa_Encendido");
    Say("Phase 3 complete: two beams in orbit", true);
    Log::Info(L"[f3] fase 3 completa");
}

void UpdateSequence(float dt) {
    Sim& s = g_s;
    if (!s.seq) return;
    s.clock += dt;
    if (g_music != kInvalidVoice && AudioService::TrackPlaying()) {
        const double track = AudioService::TrackTime();
        if (track >= 0.0) s.clock = static_cast<float>(track);
    }
    const float t = s.clock;
    UpdateCamera(t);
    UpdateLook(t);
    while (s.line < kLineCount && t >= kLines[s.line].t) {
        const Line& line = kLines[s.line];
        CinematicBars::SetCaption(line.text, line.ok ? CinematicBars::OkColor() : CinematicBars::TextColor());
        ++s.line;
    }
    while (s.fired < 5 && t >= kFireAt[s.fired]) {
        Fire(s.fired);
        ++s.fired;
    }
    if (!s.silent && t >= kSilence) s.silent = true;
    if (!s.locked && t >= kLock) {
        s.locked = true;
        Sfx::Play("shockwave", -3.0f);
        sfxfile::Play("maquina_enciende", -4.0f);
        Views::Shake(0.06f, 1.6f);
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
        for (const Check& c : g_checks) {
            if (!c.ok) {
                g_targetBox = c.box;
                g_targetNode = c.node;
                break;
            }
        }
        if (g_targetBox.empty()) {
            g_targetBox = "Mesa_Encendido";
            g_targetNode = "Fase3_Inyectar";
        }
        g_place = PlaceFor(g_targetBox);
        SetMapButtonGlow(!g_place.empty());
        GameObject* owner = FindByPath(SceneService::MutableRoots(), "Mandos");
        if (owner && !view_travel::Busy()) {
            const GameObject* target = nullptr;
            const GameObject* box = focusnav::FindBox(g_targetBox);
            const std::string& current = Views::Current();
            if (current == g_targetBox) {
                target = Mando(g_targetNode);
            } else if (box && box->parent && box->parent->name == current) {
                target = box;
            }
            if (target) ghost_frame::ShowGuide(*owner, target);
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
        const UiColor color = g_s.fresh ? (good ? kOk : kBad) : kFrame;
        const float px = cx + std::clamp(r.seenH * 7.0f, -18.0f, 18.0f);
        const float py = cy - std::clamp(r.seenV * 7.0f, -18.0f, 18.0f);
        ui.AddRect(UiRect{px - 1.0f, py - 1.0f, 3.0f, 3.0f}, color);
    }
}

void PaintScope(UiDrawList& ui) {
    Put(ui, 4.0f, 2.0f, "PILOT ORBIT", kHead);
    Put(ui, 126.0f, 2.0f, g_s.pilot == 0 ? "NO SHOT" : (g_s.fresh ? "LIVE" : "STALE"), g_s.fresh ? kOk : kWarn);
    for (int i = 0; i < 2; ++i) {
        const Ring& r = g_s.ring[i];
        Scope(ui, 28.0f + 62.0f * static_cast<float>(i), 33.0f, r, g_s.pilotFlying);
        const float y = 12.0f + 20.0f * static_cast<float>(i);
        const UiColor color = g_s.fresh ? (RingGood(r) ? kOk : kBad) : kDim;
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
    if (UiDrawList* ui = pantallas::Claim("Pantalla_Colision")) PaintScope(*ui);
    for (int i = 0; i < 4; ++i) {
        const std::string name = std::string("Pantalla_") + kInjectorName[i];
        if (UiDrawList* ui = pantallas::Claim(name.c_str())) PaintInjector(*ui, i);
    }
    if (UiDrawList* ui = pantallas::Claim("Pantalla_InyAxial")) PaintPilot(*ui);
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
            if (child && child->light && child->name.rfind("Acel_", 0) == 0) {
                g_rigs.push_back({child.get(), child->light->intensity,
                                  dx::XMFLOAT3{child->transform.position[0], child->transform.position[1],
                                               child->transform.position[2]}});
            }
        }
    }
    if (GameObject* machine = FindByPath(SceneService::MutableRoots(), "Maquina")) Collect(*machine);
    BuildControls();
    g_ready = true;
    Log::Info(L"[f3] fase 3 lista: " + std::to_wstring(g_controls.size()) + L" mandos");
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
    UpdateLamps();
    for (const auto& control : g_controls) control->Animate(dt);
    for (const auto& needle : g_needles) needle(dt);
    DrawScreens();
    DrawGuide(dt);
}

void Shutdown() {
    if (g_s.seq) Views::SetCinematic(false);
    EndCinema();
    for (const auto& tagged : g_tagged) {
        GameWorld::Unregister(tagged.first);
        if (tagged.second) {
            auto& list = tagged.first->scripts;
            list.erase(std::remove(list.begin(), list.end(), std::string(kTag)), list.end());
        }
    }
    for (const Part& p : g_parts) {
        if (p.move == Move::X) p.node->transform.position[0] = p.base;
        if (p.move == Move::Z) p.node->transform.position[2] = p.base;
        if (p.move == Move::Pitch) p.node->transform.rotation[0] = p.base;
        if (p.move == Move::Yaw) p.node->transform.rotation[1] = p.base;
    }
    g_tagged.clear();
    g_controls.clear();
    g_needles.clear();
    g_parts.clear();
    g_leds.clear();
    g_rigs.clear();
    g_later.clear();
    g_checks.clear();
    g_place.clear();
    g_s = Sim{};
    g_ready = false;
}

bool Done() { return g_s.done; }

const std::string& GuidePlace() { return g_place; }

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
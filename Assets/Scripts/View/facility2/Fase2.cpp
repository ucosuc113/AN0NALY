#include "Fase2.h"
#include "Fase1.h"
#include "FocusNav.h"
#include "Glow.h"
#include "Chip.h"
#include "Pantallas.h"
#include "Fase4.h"
#include "finales/Finales.h"
#include "../../Services/CinematicSkip.h"
#include "../../Services/CinematicBars.h"
#include "../../Services/GameFlow.h"
#include "../../Services/GameWorld.h"
#include "../../Services/GhostFrame.h"
#include "../../Services/HudOverlays.h"
#include "../../Services/MeshPoints.h"
#include "../../Services/SafeArea.h"
#include "../../Services/ScreenFlash.h"
#include "../../Services/Settings.h"
#include "../../Services/Sfx.h"
#include "../../Services/SfxFile.h"
#include "../../Services/TransformMath.h"
#include "../../Services/Views.h"
#include "../../Services/ViewTravel.h"

#include "Engine/Audio/AudioService.h"
#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Project.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Text.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/Screens.h"
#include "Engine/UI/UiDrawList.h"
#include "Engine/UI/UiService.h"

#include <DirectXMath.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;
namespace dx = DirectX;

namespace {

constexpr const char* kTag = "MandoFase2";
constexpr const wchar_t* kMusicPath = L"Assets/Audio/Instalacion2/04_fase1_vacio_y_frio.ogg";
constexpr float kMusicDb = -7.0f;
constexpr float kMusicBackDb = -22.0f;
constexpr float kDuckAt = 86.4f;
constexpr float kSequenceEnd = 92.0f;
constexpr float kEndGrace = 25.0f;

constexpr int kNotches = 5;
constexpr float kAmps[kNotches + 1] = {0.0f, 2.0f, 4.5f, 7.0f, 9.5f, 11.85f};
constexpr float kTeslaPerKa = 8.33f / 11.85f;
constexpr float kNominalTesla = 8.33f;
constexpr float kOmega = 1.5f;
constexpr float kZetaUp = 0.30f;
constexpr float kZetaDown = 1.0f;
constexpr float kTolTesla = 0.06f;
constexpr float kTolRate = 0.12f;
constexpr float kSettleHold = 1.0f;
constexpr float kFinalHold = 10.0f;

constexpr float kHeatCoeff = 0.22f;
constexpr float kQuenchTemp = 2.2f;
constexpr float kWarnTemp = 2.14f;
constexpr float kHoldTemp = 2.17f;
constexpr float kColdTemp = 1.95f;
constexpr float kPredictLimit = 2.18f;
constexpr float kQuenchKick = 2.6f;

constexpr float kBankReady = 0.95f;
constexpr float kChargeRate = 0.04f;
constexpr float kBankLeak = 0.003f;
constexpr float kBankDump = 0.35f;
constexpr float kBandHalf = 0.025f;
constexpr float kTapStep = 0.04f;
constexpr float kLoadSag = 0.006f;
constexpr int kBudget = 6;
constexpr int kIdeal[4] = {2, 3, 1, 2};

constexpr float kNotchAt[kNotches] = {9.6f, 19.2f, 28.8f, 48.0f, 67.2f};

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
    Box(0.0f, "Mesa_Encendido", 0.04f),
    Box(4.8f, "Potencia_Pantalla", 0.05f),
    {9.6f, nullptr, {-3.0f, -2.6f, 14.0f}, {-5.5f, -3.4f, 16.5f}, {-15.0f, -4.5f, 26.0f}, {-15.0f, -4.5f, 26.0f}, 40.0f, 35.0f, -5.0f, -2.0f},
    {14.4f, nullptr, {3.0f, -6.4f, 14.0f}, {5.5f, -5.6f, 16.5f}, {15.0f, -4.5f, 26.0f}, {15.0f, -4.5f, 26.0f}, 40.0f, 35.0f, 5.0f, 2.0f},
    {19.2f, nullptr, {0.0f, -8.0f, 6.0f}, {0.0f, -6.4f, 8.6f}, {0.0f, -3.0f, 30.0f}, {0.0f, -3.6f, 30.0f}, 62.0f, 56.0f, 0.0f, 0.0f},
    {24.0f, nullptr, {-9.0f, 1.0f, 14.0f}, {-19.0f, 0.2f, 14.5f}, {-18.0f, -4.5f, 26.0f}, {-27.0f, -4.5f, 26.0f}, 46.0f, 44.0f, 0.0f, 0.0f},
    {28.8f, nullptr, {-4.0f, -2.2f, 17.0f}, {-6.0f, -2.8f, 18.5f}, {-11.0f, -4.5f, 26.0f}, {-9.0f, -4.5f, 26.0f}, 52.0f, 46.0f, -3.0f, 0.0f},
    {33.6f, nullptr, {4.0f, -6.6f, 17.0f}, {6.0f, -6.0f, 18.5f}, {10.0f, -4.5f, 26.0f}, {8.0f, -4.5f, 26.0f}, 52.0f, 46.0f, 3.0f, 0.0f},
    {38.4f, nullptr, {-12.0f, -3.0f, 16.0f}, {-14.5f, -3.0f, 18.0f}, {-32.0f, -4.5f, 26.0f}, {-34.0f, -4.5f, 26.0f}, 52.0f, 45.0f, -8.0f, 0.0f},
    {43.2f, nullptr, {11.0f, 1.0f, 13.0f}, {17.0f, 2.0f, 13.5f}, {22.0f, -3.5f, 26.0f}, {27.0f, -3.5f, 26.0f}, 48.0f, 46.0f, 4.0f, 0.0f},
    {48.0f, nullptr, {-2.5f, -1.0f, 16.0f}, {-6.5f, -2.8f, 19.0f}, {-13.0f, -4.5f, 26.0f}, {-13.0f, -4.5f, 26.0f}, 44.0f, 34.0f, 0.0f, -6.0f},
    {52.8f, nullptr, {2.5f, -7.6f, 16.0f}, {6.5f, -6.2f, 19.0f}, {13.0f, -4.5f, 26.0f}, {13.0f, -4.5f, 26.0f}, 44.0f, 34.0f, 0.0f, 6.0f},
    {57.6f, nullptr, {3.0f, -3.0f, 20.0f}, {2.0f, -5.0f, 22.0f}, {0.0f, 24.0f, 26.0f}, {0.0f, 27.0f, 26.0f}, 62.0f, 50.0f, 0.0f, 14.0f},
    {62.4f, nullptr, {0.0f, 0.5f, 3.0f}, {0.0f, -2.0f, 8.0f}, {0.0f, -4.5f, 26.0f}, {0.0f, -4.5f, 26.0f}, 68.0f, 56.0f, 0.0f, 0.0f},
    {66.6f, nullptr, {0.0f, -2.0f, 8.0f}, {0.0f, -2.0f, 8.0f}, {0.0f, -4.5f, 26.0f}, {0.0f, -4.5f, 26.0f}, 56.0f, 56.0f, 0.0f, 0.0f},
    {67.2f, nullptr, {-19.0f, -0.5f, 14.5f}, {0.0f, -1.0f, 4.0f}, {-21.0f, -4.5f, 26.0f}, {0.0f, -4.5f, 26.0f}, 40.0f, 70.0f, -9.0f, 0.0f},
    {72.0f, nullptr, {8.0f, 2.0f, 6.0f}, {19.0f, -0.5f, 7.0f}, {19.0f, -4.5f, 26.0f}, {25.0f, -4.5f, 26.0f}, 36.0f, 32.0f, -11.0f, -6.0f},
    {76.8f, nullptr, {-7.0f, -4.5f, 26.0f}, {3.0f, -4.5f, 26.0f}, {13.0f, -4.5f, 26.0f}, {13.0f, -4.5f, 26.0f}, 54.0f, 40.0f, -12.0f, 8.0f},
    {81.6f, nullptr, {-25.0f, 1.5f, 16.0f}, {-18.0f, 0.0f, 17.5f}, {4.0f, -5.0f, 27.0f}, {13.0f, -4.5f, 26.0f}, 46.0f, 38.0f, 3.0f, 0.0f},
    Box(86.4f, "Monitor3", 0.03f),
    Box(89.4f, "Mesa_Encendido", 0.035f),
};
constexpr size_t kShotCount = sizeof(kShots) / sizeof(kShots[0]);

struct Line {
    float t;
    const char* text;
    bool ok;
};

constexpr Line kLines[] = {
    {0.8f, "MAGNETIC CONFINEMENT", false},
    {9.6f, "MAGNETS ENERGISING", false},
    {28.8f, "COIL STRINGS SYNCHRONISING", false},
    {48.0f, "APERTURES OPENING", false},
    {57.6f, "APPROACHING NOMINAL FIELD", false},
    {66.6f, "", false},
    {67.2f, "CONFINEMENT LOCKED", true},
    {76.8f, "FIELD STABLE AT 8.33 T", true},
};
constexpr size_t kLineCount = sizeof(kLines) / sizeof(kLines[0]);

struct Mark {
    float t;
    float v;
};

constexpr Mark kExposure[] = {{0.0f, -0.35f}, {9.6f, 0.45f},  {28.8f, 0.4f},  {57.6f, 0.35f}, {66.59f, 0.55f},
                              {66.6f, -0.9f}, {67.19f, -0.9f}, {67.2f, 0.25f}, {76.8f, 0.05f}, {86.4f, 0.0f}};
constexpr Mark kContrast[] = {{0.0f, 1.08f}, {57.6f, 1.14f}, {66.6f, 1.22f}, {67.2f, 1.15f}, {86.4f, 1.0f}};
constexpr Mark kSaturation[] = {{0.0f, 0.75f},  {28.8f, 0.95f}, {66.59f, 1.1f}, {66.6f, 0.55f},
                               {67.19f, 0.55f}, {67.2f, 1.2f},  {86.4f, 1.0f}};
constexpr Mark kLevel[] = {{0.0f, 0.3f},  {9.6f, 1.5f},   {28.8f, 1.4f}, {57.6f, 1.5f}, {66.59f, 2.0f},
                           {66.6f, 0.0f}, {67.19f, 0.0f}, {67.2f, 1.7f}, {76.8f, 1.4f}};
constexpr Mark kDrive[] = {{0.0f, 0.0f},   {9.6f, 0.15f},  {19.2f, 0.3f},  {28.8f, 0.45f}, {38.4f, 0.6f},
                          {48.0f, 0.75f}, {57.6f, 0.85f}, {66.59f, 1.3f}, {66.6f, 0.0f},  {67.19f, 0.0f},
                          {67.2f, 1.5f},  {76.8f, 1.0f},  {92.0f, 0.8f}};
constexpr Mark kPanels[] = {{0.0f, 0.0f},   {9.6f, 0.12f},  {19.2f, 0.25f}, {28.8f, 0.4f}, {38.4f, 0.55f},
                           {48.0f, 0.65f}, {57.6f, 0.75f}, {66.59f, 0.8f}};
constexpr Mark kWall[] = {{0.0f, 0.0f}, {28.8f, 0.0f}, {66.59f, 0.14f}, {66.6f, 0.0f}, {67.2f, 0.0f}, {72.0f, 1.0f}};

constexpr float kSilence = 66.6f;
constexpr float kIgnition = 67.2f;
constexpr float kBeat = 0.6f;
constexpr float kAxisY = -4.5f;
constexpr float kAxisZ = 26.0f;
constexpr const char* kShotBoxes[] = {"Mesa_Encendido", "Potencia_Pantalla", "Monitor3"};
constexpr float kRiserLead = 2.6f;
constexpr float kShaftSpeed = 110.0f;

enum class Move { SlideX, SlideZ, Turn };

struct Part {
    GameObject* node;
    Move move;
    float amount;
    float at;
    float span;
    float base;
    float now;
};

struct Lamp {
    GameObject* node;
    std::string slot;
    dx::XMFLOAT3 glow;
    float along;
    float around;
    int zone;
};

const char* const kOwned[] = {
    "Mesa_Grupo", "Mesa_Carga", "Mesa_Pot_Tap", "Mesa_Transferencia", "Mesa_Reparto_Imanes", "Mesa_Reparto_Radiofrec",
    "Mesa_Reparto_Refri", "Mesa_Rearme", "Mesa_Descarga", "Sector1_Campo", "Sector2_Campo", "Sector3_Campo",
    "Sector4_Campo", "Sector1_Medidor_Aguja", "Sector2_Medidor_Aguja", "Sector3_Medidor_Aguja",
    "Sector4_Medidor_Aguja", "Fase2_Excitacion", "Fase2_Corriente", "Fase2_Campo_Aguja", "Mesa_Pot_Voltaje_Aguja",
    "Mesa_Condensador_Aguja", "Mesa_Pot_Total_Aguja", "Imanes_Campo_Aguja", "Potencia_Fase2_Aguja",
    "General_Tension_Aguja", "General_Carga_Aguja",
};

struct Sim {
    bool group = false;
    bool charge = false;
    bool transfer = false;
    bool armed = false;
    int tap = 0;
    int split[3]{};
    int sector[4]{};
    float bank = 0.0f;
    float dump = 0.0f;
    int press[2]{};
    bool excite = false;
    int lever = 0;
    int stable = 0;
    bool frozen = false;
    bool done = false;
    float B = 0.0f;
    float dB = 0.0f;
    float zeta = kZetaUp;
    float settle = 0.0f;
    float hold = 0.0f;
    float warn = 0.0f;
    bool collapse = false;
    bool seq = false;
    float seqClock = 0.0f;
    size_t cut = 0;
    size_t line = 0;
    float beat = -1.0f;
    bool silent = false;
    bool lit = false;
    int notch = 0;
    bool ducked = false;
    float endWait = 0.0f;
    float flash = 0.0f;
    bool flashOwned = false;
    float surge = 0.0f;
    float rumble = 0.0f;
    bool riser[kNotches]{};
    bool released = false;
    int rearms = 0;
    int kicks = 0;
    float beamHeat = 0.0f;
    float drive = 1.0f;
    std::string origin;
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

struct Rig {
    GameObject* node;
    float intensity;
    dx::XMFLOAT3 pos;
    dx::XMFLOAT3 color;
};

struct Spin {
    GameObject* node;
    float base;
    float speed;
    int minNotch;
    float now;
    float angle;
    bool shared;
};

struct Check {
    bool ok;
    std::string label;
    std::string hint;
    std::string box;
    std::string node;
};

Sim g_s;
std::vector<Later> g_later;
std::vector<std::unique_ptr<Interactable>> g_controls;
std::vector<std::pair<GameObject*, bool>> g_tagged;
std::vector<std::function<void(float)>> g_animators;
std::vector<Rig> g_rigs;
std::vector<Spin> g_spins;
std::vector<Part> g_parts;
std::vector<Lamp> g_leds;
std::vector<float> g_trace;
float g_traceClock = 0.0f;
GameObject* g_owner = nullptr;
GameObject* g_camera = nullptr;
float g_fov = 0.0f;
ColorGrading g_grade;
dx::XMFLOAT3 g_wallGlow{};
bool g_wallSaved = false;
bool g_cinema = false;
std::vector<Check> g_checks;
Toast g_toast;
std::string g_place;
std::string g_targetBox;
std::string g_targetNode;
float g_hintLeft = 0.0f;
float g_clock = 0.0f;
bool g_ready = false;
bool g_active = false;
VoiceId g_music = kInvalidVoice;
VoiceId g_loop = kInvalidVoice;
VoiceId g_hum = kInvalidVoice;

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

std::wstring ProjectFile(const wchar_t* relative) {
    std::wstring root = SceneService::ProjectRoot();
    if (!root.empty() && root.back() != L'/' && root.back() != L'\\') root += L'/';
    return root + relative;
}

bool PowerOn() {
    return fase1::Mains() && fase1::LineClosed(0) && fase1::LineClosed(1) && fase1::CutClosed();
}

float LoadTotal() {
    return fase1::LoadUnits() + (g_s.group ? 2.0f : 0.0f) + (g_s.group && g_s.charge ? 2.0f : 0.0f) +
           (g_s.released ? 2.0f * static_cast<float>(g_s.split[1]) : 0.0f);
}

float Voltage() {
    if (!PowerOn()) return 0.0f;
    return 1.0f + kTapStep * static_cast<float>(g_s.tap - 2) - kLoadSag * LoadTotal();
}

float Eff() {
    const float mean = 0.5f * static_cast<float>(fase1::PumpFlow(2) + fase1::PumpFlow(3));
    return mean * (0.5f + 0.25f * static_cast<float>(g_s.split[2]));
}

float PredictedPeak() { return 1.9f + kHeatCoeff * 3.0f / std::max(2.0f, Eff()); }

float MagnetHeat() {
    const float f = std::clamp(g_s.B / kNominalTesla, 0.0f, 1.3f);
    return kHeatCoeff * f * f * 3.0f / std::max(2.0f, Eff());
}

std::string CoolingFault() {
    if (!fase1::CryoHolding()) return "Cryogenics are not holding 1.9 K";
    if (fase1::Temperature() > kColdTemp) return "Magnets above 1.95 K: wait for the cryogenics";
    if (fase1::PumpFlow(2) > 3 || fase1::PumpFlow(3) > 3) return "Pumps 3 and 4 would overheat during the ramp";
    if (PredictedPeak() > kPredictLimit) return "Cooling cannot remove the ramp heat: pumps 3 and 4 to mark 4";
    return std::string();
}

int SectorsAligned() {
    int n = 0;
    for (int i = 0; i < 4; ++i) n += g_s.sector[i] == kIdeal[i] ? 1 : 0;
    return n;
}

bool SplitOk() {
    return g_s.split[1] == 0 && g_s.split[0] >= 3 && g_s.split[2] >= 2 &&
           g_s.split[0] + g_s.split[1] + g_s.split[2] <= kBudget;
}

std::vector<Check> BuildChecks() {
    std::vector<Check> list;
    char buf[64];

    std::string supplyNode = "Potencia_Cuchilla1";
    if (!fase1::LineClosed(0)) {
        supplyNode = "Potencia_Cuchilla1";
    } else if (!fase1::LineClosed(1)) {
        supplyNode = "Potencia_Cuchilla2";
    } else if (!fase1::Mains()) {
        supplyNode = "Potencia_Cuchilla3";
    }
    list.push_back({PowerOn(), "SUPPLY", "Close the power lines", "Potencia_Lineas", supplyNode});

    std::snprintf(buf, sizeof(buf), "BANK %d%%", static_cast<int>(g_s.bank * 100.0f));
    std::string bankHint = "Wait for the bank to charge";
    std::string bankNode;
    if (!g_s.group) {
        bankHint = "Start the rectifier group on the power desk";
        bankNode = "Mesa_Grupo";
    } else if (!g_s.charge) {
        bankHint = "Turn the charge wheel to fill the capacitor bank";
        bankNode = "Mesa_Carga";
    }
    list.push_back({g_s.bank >= kBankReady, buf, bankHint, "Mesa_Potencia", bankNode});

    std::snprintf(buf, sizeof(buf), "BUS %.3f PU", Voltage());
    list.push_back({PowerOn() && std::fabs(Voltage() - 1.0f) <= kBandHalf, buf,
                    "Turn the tap changer until the bus reads 1.000 +/- 0.025", "Mesa_Potencia", "Mesa_Pot_Tap"});

    list.push_back({g_s.transfer, "TRANSFER", "Close the transfer switch with the bank above 95%", "Mesa_Potencia",
                    "Mesa_Transferencia"});

    std::string splitNode = "Mesa_Reparto_Refri";
    if (g_s.split[1] != 0) {
        splitNode = "Mesa_Reparto_Radiofrec";
    } else if (g_s.split[0] < 3) {
        splitNode = "Mesa_Reparto_Imanes";
    }
    list.push_back({SplitOk(), "POWER SPLIT", "Magnets 3-4, cooling 2 or more, radio-frequency 0, total up to 6",
                    "Mesa_Potencia", splitNode});

    std::snprintf(buf, sizeof(buf), "SECTORS %d/4", PowerOn() ? SectorsAligned() : 0);
    std::string sectorNode = "Sector1_Campo";
    for (int i = 0; i < 4; ++i) {
        if (g_s.sector[i] != kIdeal[i]) {
            sectorNode = "Sector" + std::to_string(i + 1) + "_Campo";
            break;
        }
    }
    list.push_back({PowerOn() && SectorsAligned() == 4, buf, "Turn each sector dial until its needle points straight up",
                    "Imanes_Sectores", sectorNode});

    list.push_back({g_s.armed, "PROTECTION", "Press the green rearm button to arm quench protection", "Mesa_Potencia",
                    "Mesa_Rearme"});

    list.push_back({fase1::EmergencyOk(), "EMERGENCY", "Keep the cutoff closed and both cryo valves open", "Emergencia",
                    fase1::CutClosed() ? "Emergencia_Criogenico1" : "Emergencia_Corte1"});

    const std::string fault = CoolingFault();
    std::snprintf(buf, sizeof(buf), "COOLING %.2f K", fase1::Temperature());
    list.push_back({fault.empty(), buf, fault, "Mesa_Refri", "Mesa_Bomba3_Caudal"});

    return list;
}

bool AllOk() {
    for (const Check& c : g_checks) {
        if (!c.ok) return false;
    }
    return true;
}

void StartMusic() {
    if (g_music != kInvalidVoice) return;
    g_music = AudioService::PlayTrackFile(ProjectFile(kMusicPath), kMusicDb, false);
    Log::Info(g_music != kInvalidVoice ? L"[f2] pista de la fase 2 en marcha" : L"[f2] la pista no arranco");
}

void StopMusic() {
    if (g_music == kInvalidVoice) return;
    AudioService::StopTrack();
    g_music = kInvalidVoice;
}

double SequenceTime() {
    if (g_music != kInvalidVoice && AudioService::TrackPlaying()) {
        const double t = AudioService::TrackTime();
        if (t >= 0.0) return t;
    }
    return g_s.seqClock;
}

void Flash(float amount) {
    if (Settings::ReduceFlashing()) return;
    g_s.flash = amount;
    g_s.flashOwned = true;
}

template <size_t N>
float Curve(const Mark (&keys)[N], float t) {
    if (t <= keys[0].t) return keys[0].v;
    for (size_t i = 1; i < N; ++i) {
        if (t < keys[i].t) {
            const float u = (t - keys[i - 1].t) / (keys[i].t - keys[i - 1].t);
            return keys[i - 1].v + (keys[i].v - keys[i - 1].v) * u;
        }
    }
    return keys[N - 1].v;
}

float Smooth(float u) {
    u = Clamp01(u);
    return u * u * (3.0f - 2.0f * u);
}

dx::XMFLOAT3 Mix(const dx::XMFLOAT3& a, const dx::XMFLOAT3& b, float u) {
    return {a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u, a.z + (b.z - a.z) * u};
}

void Place(GameObject& node, const dx::XMFLOAT3& p) {
    node.transform.position[0] = p.x;
    node.transform.position[1] = p.y;
    node.transform.position[2] = p.z;
}

void Size(GameObject& node, float x, float y, float z) {
    node.transform.scale[0] = x;
    node.transform.scale[1] = y;
    node.transform.scale[2] = z;
}

Material* WallMaterial() {
    MaterialCache* materials = SceneService::Materials();
    return materials ? materials->GetMutable(glow::HexMaterial()) : nullptr;
}

void EndCinema() {
    if (!g_cinema) return;
    g_cinema = false;
    if (g_camera && g_camera->camera) {
        g_camera->camera->fovYDegrees = g_fov;
        g_camera->camera->grade = g_grade;
    }
    for (const Rig& rig : g_rigs) Place(*rig.node, rig.pos);
    for (const Lamp& led : g_leds) {
        auto& list = led.node->runtimeMaterials;
        list.erase(std::remove_if(list.begin(), list.end(),
                                  [&led](const GameObject::RuntimeMaterial& entry) { return entry.materialName == led.slot; }),
                   list.end());
    }
}

void StopHum() {
    if (g_hum == kInvalidVoice) return;
    sfxfile::Stop(g_hum);
    g_hum = kInvalidVoice;
}

void RegisterBox(const char* name) {
    if (Views::Has(name)) return;
    GameObject* box = focusnav::FindBox(name);
    dx::XMFLOAT3 eye{}, target{};
    if (box && focusnav::Framing(*box, eye, target)) {
        Views::Register(name, eye, target, box->parent ? box->parent->name : std::string());
    }
}

void Arc() {
    Sim& s = g_s;
    s.transfer = false;
    s.bank = 0.0f;
    s.armed = false;
    sfxfile::Play("crujido_termico_a", -2.0f);
    After(0.3f, [] { sfxfile::Play("crujido_termico_b", -4.0f); });
    Beep(true);
    Views::Shake(0.015f, 0.5f);
    Flash(0.5f);
    Say("ARC: the bank was not charged", false);
    Log::Info(L"[f2] arco en potencia: transferencia con el banco sin cargar");
}

void Trip(const char* why) {
    Sim& s = g_s;
    const bool wasSeq = s.seq;
    s.seq = false;
    s.done = false;
    s.frozen = false;
    s.excite = false;
    s.lever = 0;
    s.stable = 0;
    s.settle = 0.0f;
    s.hold = 0.0f;
    s.collapse = true;
    s.released = false;
    s.beamHeat = 0.0f;
    s.drive = 1.0f;
    s.armed = false;
    s.transfer = false;
    s.bank = 0.0f;
    s.notch = 0;
    s.zeta = kZetaDown;
    glow::Dim(0);
    glow::Dim(1);
    s.surge = 0.0f;
    StopHum();
    fase1::KickTemperature(kQuenchKick);
    if (wasSeq) {
        EndCinema();
        StartCoroutine(CinematicBars::Hide(), g_owner);
        Views::SetCinematic(false);
        Views::GoTo("Mesa_Encendido");
    }
    StopMusic();
    sfxfile::Play("crujido_termico_a", -2.0f);
    After(0.35f, [] { sfxfile::Play("crujido_termico_c", -4.0f); });
    Beep(true);
    After(0.8f, [] { Beep(true); });
    Views::Shake(0.02f, 0.7f);
    Flash(0.6f);
    Say(std::string("QUENCH: ") + why + ". Redo the sequence", false);
    Log::Info(L"[f2] quench: " + Utf8ToWide(why));
}

bool Gate() {
    if (!fase1::Done()) {
        Beep(false);
        Say("Phase 1 must be complete first", false);
        return false;
    }
    if (g_s.seq || (g_s.done && !g_s.released)) {
        Beep(false);
        Say("Magnets energised: controls locked", false);
        return false;
    }
    return true;
}

bool SetGroup(bool on) {
    if (!Gate()) return false;
    Sim& s = g_s;
    if (on == s.group) return true;
    if (on && !PowerOn()) {
        Beep(true);
        Say("Group has no supply", false);
        return false;
    }
    s.group = on;
    if (!on) s.charge = false;
    sfxfile::Play(on ? "interruptor_on" : "interruptor_off", -4.0f);
    return true;
}

bool SetCharge(bool on) {
    if (!Gate()) return false;
    Sim& s = g_s;
    if (on == s.charge) return true;
    if (on && !s.group) {
        Beep(false);
        Say("Start the rectifier group first", false);
        return false;
    }
    s.charge = on;
    sfxfile::Play("volante_giro", -5.0f);
    if (on) Say("Capacitor bank charging", true);
    return true;
}

bool SetTap(int v) {
    if (!Gate()) return false;
    g_s.tap = std::clamp(v, 0, 4);
    sfxfile::Play("perilla", -6.0f);
    return true;
}

bool SetSplit(int i, int v) {
    if (!Gate()) return false;
    v = std::clamp(v, 0, 4);
    if (v == g_s.split[i]) return true;
    sfxfile::Play(v > g_s.split[i] ? "palanca_sube" : "palanca_baja", -6.0f);
    g_s.split[i] = v;
    const int total = g_s.split[0] + g_s.split[1] + g_s.split[2];
    if (total > kBudget) {
        Beep(false);
        Say("Line 3 cannot supply that split", false);
    }
    return true;
}

bool SetSector(int i, int v) {
    if (!Gate()) return false;
    g_s.sector[i] = std::clamp(v, 0, 4);
    sfxfile::Play("perilla", -6.0f);
    if (!g_s.released && g_s.sector[i] == kIdeal[i] && PowerOn()) sfxfile::Play("luz_tablero", -12.0f);
    return true;
}

bool SetTransfer(bool closed) {
    if (!Gate()) return false;
    Sim& s = g_s;
    if (closed == s.transfer) return true;
    if (!closed) {
        s.transfer = false;
        sfxfile::Play("cuchilla_abre", -4.0f);
        return true;
    }
    if (!PowerOn()) {
        Beep(true);
        Say("No supply on the bus", false);
        return false;
    }
    if (s.bank < kBankReady) {
        Arc();
        return false;
    }
    s.transfer = true;
    sfxfile::Play("cuchilla_cierra", -4.0f);
    Say("Bank connected to the magnet bus", true);
    return true;
}

bool PressRearm(int v) {
    if (v != 1) return true;
    if (!Gate()) return false;
    Sim& s = g_s;
    sfxfile::Play("boton_pulsa", -6.0f);
    s.press[0] = 1;
    After(0.18f, [] { g_s.press[0] = 0; });
    if (!PowerOn()) {
        Beep(true);
        Say("Protection has no supply", false);
        return true;
    }
    if (!fase1::EmergencyOk()) {
        Beep(true);
        Say("Emergency circuit open", false);
        return true;
    }
    s.armed = true;
    ++s.rearms;
    After(0.25f, [] { sfxfile::Play("luz_tablero", -4.0f); });
    Say("Quench protection armed", true);
    return true;
}

bool PressDump(int v) {
    if (v != 1) return true;
    if (!Gate()) return false;
    Sim& s = g_s;
    sfxfile::Play("boton_pulsa", -6.0f);
    s.press[1] = 1;
    After(0.18f, [] { g_s.press[1] = 0; });
    if (s.transfer) {
        Beep(false);
        Say("Open the transfer switch first", false);
        return true;
    }
    if (!s.charge && s.bank >= kBankReady) ++s.kicks;
    s.dump = 5.0f;
    Say("Bank discharging", true);
    return true;
}

void StartSequence() {
    Sim& s = g_s;
    s.seq = true;
    s.excite = true;
    s.seqClock = 0.0f;
    s.cut = 0;
    s.notch = 0;
    s.ducked = false;
    s.endWait = 0.0f;
    s.origin = Views::Current();
    s.line = 0;
    s.beat = -1.0f;
    s.silent = false;
    s.lit = false;
    for (const char* box : kShotBoxes) RegisterBox(box);
    g_camera = FindActiveCamera(SceneService::MutableRoots());
    if (g_camera && g_camera->camera) {
        g_fov = g_camera->camera->fovYDegrees;
        g_grade = g_camera->camera->grade;
        g_cinema = true;
    }
    Views::SetCinematic(true);
    StartCoroutine(CinematicBars::Show(), g_owner);
    sfxfile::Play("interruptor_on", -4.0f);
    Sfx::Play("lights_boom", -8.0f);
    if (g_hum == kInvalidVoice) g_hum = sfxfile::Loop("maquina_zumbido_loop", -36.0f);
    StartMusic();
    Say("Excitation: the bank feeds the magnet bus", true);
    Log::Info(L"[f2] luz 1: excitacion, empieza la secuencia");
}

bool SetExcite(int v) {
    Sim& s = g_s;
    if (v != 1) return false;
    if (s.seq || s.done) return s.excite;
    if (!fase1::Done()) {
        Beep(false);
        Say("Phase 1 must be complete first", false);
        return false;
    }
    for (const Check& c : g_checks) {
        if (!c.ok) {
            Beep(true);
            Say("Interlock open: " + c.label, false);
            return false;
        }
    }
    StartSequence();
    return true;
}

enum class Kind { Switch, Blade, Wheel, Dial, Lever, Press };

class Control : public Interactable {
public:
    Control(GameObject* node, Kind kind, int maxValue, float unit, bool manual, std::function<int()> get,
            std::function<bool(int)> set)
        : m_node(node), m_kind(kind), m_max(maxValue), m_unit(unit), m_manual(manual), m_get(std::move(get)),
          m_set(std::move(set)) {
        for (int i = 0; i < 3; ++i) {
            m_pos[i] = node->transform.position[i];
            m_rot[i] = node->transform.rotation[i];
        }
        m_shown = static_cast<float>(m_get());
    }

    bool InteractEnabled() const override { return m_manual && g_active; }

    void OnClicked(const RaycastHit&) override {
        const int v = m_get();
        if (m_max == 1) {
            m_set(1 - v);
        } else {
            m_set(v >= m_max ? 0 : v + 1);
        }
    }

    void OnWheel(int direction) override {
        if (m_kind == Kind::Press) return;
        const int v = m_get();
        const int next = std::clamp(v + direction, 0, m_max);
        if (next != v) m_set(next);
    }

    void Animate(float dt) {
        const float goal = static_cast<float>(m_get());
        m_shown += (goal - m_shown) * (1.0f - std::exp(-14.0f * dt));
        if (std::fabs(goal - m_shown) < 1e-3f) m_shown = goal;
        const dx::XMMATRIX base = dx::XMMatrixRotationRollPitchYaw(
            dx::XMConvertToRadians(m_rot[0]), dx::XMConvertToRadians(m_rot[1]), dx::XMConvertToRadians(m_rot[2]));
        const float a = dx::XMConvertToRadians(m_unit * m_shown);
        switch (m_kind) {
        case Kind::Switch:
            WriteRotation(*m_node, dx::XMMatrixRotationX(a) * base);
            break;
        case Kind::Blade:
            WriteRotation(*m_node, dx::XMMatrixRotationX(dx::XMConvertToRadians(m_unit) * (1.0f - m_shown)) * base);
            break;
        case Kind::Wheel:
        case Kind::Dial:
            WriteRotation(*m_node, dx::XMMatrixRotationY(a) * base);
            break;
        case Kind::Lever:
        case Kind::Press: {
            dx::XMFLOAT3 axis{};
            dx::XMStoreFloat3(&axis, dx::XMVector3Normalize(m_kind == Kind::Press ? base.r[1] : base.r[2]));
            for (int i = 0; i < 3; ++i) {
                const float c = i == 0 ? axis.x : (i == 1 ? axis.y : axis.z);
                m_node->transform.position[i] = m_pos[i] + c * m_unit * m_shown;
            }
            break;
        }
        }
    }

private:
    static void WriteRotation(GameObject& node, const dx::XMMATRIX& r) {
        const dx::XMFLOAT3 e = EulerDegreesOf(r);
        node.transform.rotation[0] = e.x;
        node.transform.rotation[1] = e.y;
        node.transform.rotation[2] = e.z;
    }

    GameObject* m_node;
    Kind m_kind;
    int m_max;
    float m_unit;
    bool m_manual;
    std::function<int()> m_get;
    std::function<bool(int)> m_set;
    float m_pos[3]{};
    float m_rot[3]{};
    float m_shown = 0.0f;
};

void Bind(const std::string& name, Kind kind, int maxValue, float unit, std::function<int()> get,
          std::function<bool(int)> set, bool manual = true) {
    GameObject* node = Mando(name);
    if (!node) {
        Log::Warn(L"[f2] no esta el mando " + Utf8ToWide(name));
        return;
    }
    auto control = std::make_unique<Control>(node, kind, maxValue, unit, manual, std::move(get), std::move(set));
    Control* raw = control.get();
    GameWorld::Register(node, raw);
    bool added = false;
    if (std::find(node->scripts.begin(), node->scripts.end(), kTag) == node->scripts.end()) {
        node->scripts.push_back(kTag);
        added = true;
    }
    g_tagged.push_back({node, added});
    g_animators.push_back([raw](float dt) { raw->Animate(dt); });
    g_controls.push_back(std::move(control));
}

void BindNeedle(const std::string& name, std::function<float()> value) {
    GameObject* node = Mando(name);
    if (!node) {
        Log::Warn(L"[f2] no esta la aguja " + Utf8ToWide(name));
        return;
    }
    const dx::XMMATRIX base = dx::XMMatrixRotationRollPitchYaw(dx::XMConvertToRadians(node->transform.rotation[0]),
                                                               dx::XMConvertToRadians(node->transform.rotation[1]),
                                                               dx::XMConvertToRadians(node->transform.rotation[2]));
    dx::XMVECTOR normal = dx::XMVector3Normalize(base.r[1]);
    dx::XMVECTOR up = dx::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    up = dx::XMVectorSubtract(up, dx::XMVectorMultiply(normal, dx::XMVector3Dot(up, normal)));
    if (dx::XMVectorGetX(dx::XMVector3Length(up)) < 0.2f) up = dx::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
    up = dx::XMVector3Normalize(up);
    auto shown = std::make_shared<float>(-1.0f);
    g_animators.push_back([node, normal, up, value, shown](float dt) {
        const float goal = Clamp01(value());
        if (*shown < 0.0f) *shown = goal;
        *shown += (goal - *shown) * (1.0f - std::exp(-6.0f * dt));
        const float angle = dx::XMConvertToRadians(120.0f - 240.0f * *shown);
        const dx::XMVECTOR y = dx::XMVector3TransformNormal(up, dx::XMMatrixRotationNormal(normal, angle));
        const dx::XMVECTOR x = dx::XMVector3Cross(normal, y);
        dx::XMMATRIX m = dx::XMMatrixIdentity();
        m.r[0] = x;
        m.r[1] = normal;
        m.r[2] = y;
        const dx::XMFLOAT3 e = EulerDegreesOf(m);
        node->transform.rotation[0] = e.x;
        node->transform.rotation[1] = e.y;
        node->transform.rotation[2] = e.z;
    });
}

float VoltNeedle() { return PowerOn() ? Clamp01(0.5f + (Voltage() - 1.0f) / 0.2f) : 0.0f; }

float LoadNeedle() { return Clamp01((LoadTotal() + 3.0f * g_s.B / kNominalTesla) / 16.0f); }

float SectorNeedle(int k) {
    if (!PowerOn()) return 0.0f;
    if (g_s.B > 0.05f) return Clamp01(g_s.B / 9.0f);
    return Clamp01(0.5f + 0.2f * static_cast<float>(g_s.sector[k] - kIdeal[k]));
}

void BuildControls() {
    Bind("Mesa_Grupo", Kind::Switch, 1, 55.0f, [] { return g_s.group ? 1 : 0; }, [](int v) { return SetGroup(v == 1); });
    Bind("Mesa_Carga", Kind::Wheel, 1, 180.0f, [] { return g_s.charge ? 1 : 0; }, [](int v) { return SetCharge(v == 1); });
    Bind("Mesa_Pot_Tap", Kind::Dial, 4, 54.0f, [] { return g_s.tap; }, [](int v) { return SetTap(v); });
    Bind("Mesa_Transferencia", Kind::Blade, 1, -75.0f, [] { return g_s.transfer ? 1 : 0; },
         [](int v) { return SetTransfer(v == 1); });
    const char* const split[3] = {"Mesa_Reparto_Imanes", "Mesa_Reparto_Radiofrec", "Mesa_Reparto_Refri"};
    for (int i = 0; i < 3; ++i) {
        Bind(split[i], Kind::Lever, 4, 0.036f, [i] { return g_s.split[i]; }, [i](int v) { return SetSplit(i, v); });
    }
    Bind("Mesa_Rearme", Kind::Press, 1, -0.008f, [] { return g_s.press[0]; }, [](int v) { return PressRearm(v); });
    Bind("Mesa_Descarga", Kind::Press, 1, -0.008f, [] { return g_s.press[1]; }, [](int v) { return PressDump(v); });
    for (int i = 0; i < 4; ++i) {
        Bind("Sector" + std::to_string(i + 1) + "_Campo", Kind::Dial, 4, 54.0f, [i] { return g_s.sector[i]; },
             [i](int v) { return SetSector(i, v); });
        BindNeedle("Sector" + std::to_string(i + 1) + "_Medidor_Aguja", [i] { return SectorNeedle(i); });
    }
    Bind("Fase2_Excitacion", Kind::Switch, 1, 55.0f, [] { return g_s.excite ? 1 : 0; }, [](int v) { return SetExcite(v); });
    Bind("Fase2_Corriente", Kind::Lever, kNotches, 0.0288f, [] { return g_s.lever; }, [](int) { return false; }, false);

    BindNeedle("Fase2_Campo_Aguja", [] { return g_s.B / 9.0f; });
    BindNeedle("Imanes_Campo_Aguja", [] { return g_s.B / 9.0f; });
    BindNeedle("Mesa_Condensador_Aguja", [] { return g_s.bank; });
    BindNeedle("Mesa_Pot_Voltaje_Aguja", VoltNeedle);
    BindNeedle("General_Tension_Aguja", VoltNeedle);
    BindNeedle("Mesa_Pot_Total_Aguja", LoadNeedle);
    BindNeedle("General_Carga_Aguja", LoadNeedle);
    BindNeedle("Potencia_Fase2_Aguja", [] {
        return (g_s.group ? 0.1f : 0.0f) + (g_s.transfer ? 0.1f : 0.0f) + 0.8f * g_s.B / kNominalTesla;
    });
}

void UpdateBank(float dt) {
    Sim& s = g_s;
    const bool charging = PowerOn() && s.group && s.charge;
    const float before = s.bank;
    if (charging) {
        s.bank = std::min(1.0f, s.bank + kChargeRate * dt);
    } else if (s.dump > 0.0f) {
        s.dump -= dt;
        s.bank = std::max(0.0f, s.bank - kBankDump * dt);
    } else if (!(s.transfer && s.seq)) {
        s.bank = std::max(0.0f, s.bank - kBankLeak * dt);
    }
    if (before < kBankReady && s.bank >= kBankReady) {
        sfxfile::Play("vacio_ok", -6.0f);
        Say("Capacitor bank charged", true);
    }
}

void UpdateProtection() {
    Sim& s = g_s;
    if (s.armed && !s.seq && !s.done && (!PowerOn() || !fase1::EmergencyOk())) {
        s.armed = false;
        Say("Protection disarmed: its supply was lost", false);
    }
}

void UpdateLoops() {
    const bool want = g_s.group && PowerOn();
    if (want && g_loop == kInvalidVoice) g_loop = sfxfile::Loop("grupo_loop", -26.0f, 1.2f);
    if (!want && g_loop != kInvalidVoice) {
        sfxfile::Stop(g_loop);
        g_loop = kInvalidVoice;
    }
}

void UpdatePhysics(float dt) {
    Sim& s = g_s;
    const float h = std::min(dt, 0.05f);

    if (s.frozen) {
        s.B = kNominalTesla;
        s.dB = 0.0f;
    } else if (s.collapse) {
        s.B *= std::exp(-4.0f * h);
        s.dB = 0.0f;
        if (s.B < 0.02f) {
            s.B = 0.0f;
            s.collapse = false;
        }
    } else {
        const float target = s.excite ? kAmps[s.lever] * kTeslaPerKa : 0.0f;
        const float acc = kOmega * kOmega * (target - s.B) - 2.0f * s.zeta * kOmega * s.dB;
        s.dB += acc * h;
        s.B = std::max(0.0f, s.B + s.dB * h);
        const bool near = std::fabs(s.B - target) < kTolTesla && std::fabs(s.dB) < kTolRate;
        if (s.lever > 0 && near) {
            s.settle += h;
        } else {
            s.settle = 0.0f;
        }
        if (s.lever > s.stable && s.settle >= kSettleHold) {
            s.stable = s.lever;
            sfxfile::Play("luz_tablero", -4.0f);
            if (s.stable == kNotches) {
                sfxfile::Play("vacio_ok", -4.0f);
                Log::Info(L"[f2] luz 2: las 5 muescas estables");
            }
        }
    }

    fase1::SetMagnetHeat(MagnetHeat() + s.beamHeat);

    if (!s.frozen && s.stable == kNotches && s.lever == kNotches && !s.collapse && fase1::CryoHolding() &&
        fase1::Temperature() <= kHoldTemp) {
        s.hold += h;
        if (s.hold >= kFinalHold) {
            s.frozen = true;
            sfxfile::Play("fase_lista", -4.0f);
            Log::Info(L"[f2] luz 3: campo estable");
        }
    } else if (!s.frozen) {
        s.hold = 0.0f;
    }

    s.warn = std::max(0.0f, s.warn - h);
    if ((s.seq || s.done) && !s.collapse && s.B > 0.5f) {
        const float temp = fase1::Temperature();
        if (temp > kQuenchTemp)
        {
            if (!finales::CatchQuench())
            {
                Trip(fase1::CryoHolding() ? "magnets too warm" : "cooling lost");
            }
        } else if (temp > kWarnTemp && s.warn <= 0.0f) {
            s.warn = 6.0f;
            Beep(false);
            Say(fase1::CryoHolding() ? "Magnets heating: raise pumps 3 and 4 to mark 4" : "Cooling lost: restore the cryogenics",
                false);
        }
    }
}

void Notch(int k) {
    Sim& s = g_s;
    s.lever = k;
    s.zeta = kZetaUp;
    s.settle = 0.0f;
    s.hold = 0.0f;
    s.surge = 1.0f;
    sfxfile::Play("palanca_sube", -6.0f);
    sfxfile::Play("luz_tablero", -3.0f);
    Sfx::Play("lights_boom", -9.0f + static_cast<float>(k));
    Sfx::Play("metal_groan", -12.0f + static_cast<float>(k) * 1.5f);
    After(0.25f, [] { Sfx::Play("lever_clack", -6.0f); });
    Views::Shake(0.012f + 0.007f * static_cast<float>(k), 0.9f + 0.15f * static_cast<float>(k));
    if (g_hum != kInvalidVoice) AudioService::SetVoiceVolumeDb(g_hum, -34.0f + 5.0f * static_cast<float>(k), 1.2f);
    if (k == kNotches) {
        sfxfile::Play("maquina_enciende", -3.0f);
        Sfx::Play("shockwave", -3.0f);
        After(0.4f, [] { Sfx::Play("plasma_ignite", -5.0f); });
        After(0.9f, [] { Sfx::Play("portal_on", -9.0f); });
        Views::Shake(0.07f, 1.8f);
    }
    Log::Info(L"[f2] muesca " + std::to_wstring(k));
}

void Finish() {
    Sim& s = g_s;
    s.seq = false;
    s.done = true;
    s.frozen = true;
    s.stable = kNotches;
    if (CinematicSkip::Active()) {
        s.B = kNominalTesla;
        s.dB = 0.0f;
    }
    EndCinema();
    StartCoroutine(CinematicBars::Hide(), g_owner);
    Views::SetCinematic(false);
    Views::GoTo("Mesa_Encendido");
    g_hintLeft = 6.0f;
    Say("Phase 2 complete: the field is stable", true);
    Log::Info(L"[f2] fase 2 completa");
}

void UpdateCamera(float t) {
    Sim& s = g_s;
    while (s.cut < kShotCount && t >= kShots[s.cut].t) {
        const Shot& shot = kShots[s.cut];
        if (shot.box) {
            const float next = s.cut + 1 < kShotCount ? kShots[s.cut + 1].t : kSequenceEnd;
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
    const float next = s.cut < kShotCount ? kShots[s.cut].t : kSequenceEnd;
    const float u = Clamp01((t - shot.t) / std::max(0.1f, next - shot.t));
    float k = 0.5f * (u + Smooth(u));
    if (shot.t == kIgnition) k = 1.0f - std::pow(1.0f - u, 4.0f);
    const float roll = shot.roll0 + (shot.roll1 - shot.roll0) * k;
    Views::Pose(Mix(shot.eye0, shot.eye1, k), Mix(shot.target0, shot.target1, k), roll);
    if (g_cinema) g_camera->camera->fovYDegrees = shot.fov0 + (shot.fov1 - shot.fov0) * k;
}

void UpdateGrade(float t) {
    if (!g_cinema) return;
    ColorGrading grade = g_grade;
    grade.enabled = true;
    grade.exposure = g_grade.exposure + Curve(kExposure, t);
    grade.contrast = Curve(kContrast, t);
    grade.saturation = Curve(kSaturation, t);
    g_camera->camera->grade = grade;
}

void UpdateCues(float t) {
    Sim& s = g_s;
    CinematicBars::Follow(2, t / kSequenceEnd);
    while (s.line < kLineCount && t >= kLines[s.line].t) {
        const Line& line = kLines[s.line];
        CinematicBars::SetCaption(line.text, line.ok ? UiColor{1.0f, 0.78f, 0.46f, 1.0f} : UiColor{0.84f, 0.90f, 0.96f, 1.0f});
        ++s.line;
    }
    if (t >= 9.6f && t < kSilence) {
        const float beat = std::floor((t - 9.6f) / kBeat);
        if (beat > s.beat) {
            s.beat = beat;
            const int n = static_cast<int>(beat);
            if (n % 8 == 0) {
                Sfx::Play("metal_groan", -16.0f, 0.8f);
                Views::Shake(0.004f + 0.0002f * static_cast<float>(n), 0.45f);
            }
            if (t >= 57.6f && n % 4 == 3) Sfx::Play("spark", -10.0f);
        }
    }
    if (!s.silent && t >= kSilence && t < kIgnition) {
        s.silent = true;
        glow::Dim(0);
        glow::Dim(1);
        if (g_hum != kInvalidVoice) AudioService::SetVoiceVolumeDb(g_hum, -60.0f, 0.08f);
    }
    if (!s.lit && t >= kIgnition) {
        s.lit = true;
        Sfx::Play("lights_boom", -3.0f, 0.75f);
    }
}

void UpdateSequence(float dt) {
    Sim& s = g_s;
    if (!s.seq) return;
    if (CinematicSkip::Active()) StopMusic();
    dt *= CinematicSkip::Rate();
    s.seqClock += dt;
    const double t = SequenceTime();
    const float now = static_cast<float>(t);
    UpdateCamera(now);
    UpdateGrade(now);
    UpdateCues(now);
    for (int n = 0; n < kNotches; ++n) {
        if (s.riser[n] || t < kNotchAt[n] - kRiserLead) continue;
        s.riser[n] = true;
        Sfx::Play("laser_rise", -9.0f + static_cast<float>(n));
    }
    s.rumble -= dt;
    if (s.rumble <= 0.0f && (now < kSilence || now >= kIgnition)) {
        s.rumble = 0.5f;
        if (s.surge < 0.2f && now < 76.8f) Views::Shake(0.0015f * static_cast<float>(1 + s.notch), 0.6f);
    }
    while (s.notch < kNotches && t >= kNotchAt[s.notch]) {
        Notch(s.notch + 1);
        ++s.notch;
    }
    if (!s.ducked && t >= kDuckAt && g_music != kInvalidVoice) {
        AudioService::SetVoiceVolumeDb(g_music, kMusicBackDb, 4.0f);
        s.ducked = true;
    }
    if (t >= kSequenceEnd) {
        if (!s.frozen) {
            s.endWait += dt;
            if (s.endWait < kEndGrace) return;
        }
        Finish();
    }
}

void CinemaLights(float t) {
    if (!g_cinema || g_s.cut == 0) return;
    const Shot& shot = kShots[g_s.cut - 1];
    dx::XMFLOAT3 eye = dx::XMFLOAT3{0.0f, -2.0f, 10.0f};
    dx::XMFLOAT3 target{0.0f, kAxisY, kAxisZ};
    if (!shot.box) {
        eye = shot.eye0;
        target = shot.target0;
    }
    const float level = Curve(kLevel, t);
    const bool after = t >= kIgnition;
    int front = 0;
    int core = 0;
    for (const Rig& rig : g_rigs) {
        const bool isCore = rig.node->name.rfind("Acel_Nucleo", 0) == 0;
        rig.node->active = level > 0.0f;
        if (!rig.node->light) continue;
        if (isCore) {
            const float side = core++ == 0 ? -1.0f : 1.0f;
            Place(*rig.node, {side * (after ? 5.0f : 13.0f), kAxisY, kAxisZ - 1.5f});
            rig.node->light->color = after ? dx::XMFLOAT3{0.55f, 0.42f, 1.0f} : rig.color;
            const float ramp = Curve(kDrive, t);
            rig.node->light->intensity = level > 0.0f ? rig.intensity * (0.4f + ramp) : 0.0f;
        } else {
            const bool key = front++ == 0;
            dx::XMFLOAT3 p = Mix(eye, target, key ? 0.3f : 0.65f);
            p.y += key ? 3.0f : 5.0f;
            if (after) {
                p = key ? dx::XMFLOAT3{target.x, target.y + 11.0f, target.z - 6.0f}
                        : dx::XMFLOAT3{target.x + (eye.x < target.x ? 9.0f : -9.0f), target.y - 7.0f, target.z - 5.0f};
            }
            Place(*rig.node, p);
            rig.node->light->color = key ? rig.color : dx::XMFLOAT3{0.6f, 0.65f, 1.0f};
            rig.node->light->intensity = rig.intensity * level * (key ? 0.9f : 0.6f);
        }
    }
}

void UpdateLights(float dt) {
    Sim& s = g_s;
    s.surge = std::max(0.0f, s.surge - dt / 1.3f);
    const bool lit = s.notch >= 1;
    const float t = s.seq ? static_cast<float>(SequenceTime()) : 0.0f;
    float hex = 0.0f;
    if (s.seq) {
        const bool dark = t >= kSilence && t < kIgnition;
        const float reach = dark ? 0.0f : (t >= kIgnition ? 1.01f : Curve(kPanels, t));
        hex = Curve(kWall, t);
        if (reach > 0.0f) {
            glow::Restore(0, 0.0f, reach);
            glow::Restore(1, 0.0f, reach);
        }
    } else if (s.done) {
        hex = 1.0f;
        glow::Restore(0, 0.0f, 1.01f);
        glow::Restore(1, 0.0f, 1.01f);
    }
    glow::SetHexProgress(hex);
    if (Material* wall = WallMaterial()) {
        if (!g_wallSaved) {
            g_wallGlow = wall->emissiveColor;
            g_wallSaved = true;
        }
        dx::XMFLOAT3 tint = g_wallGlow;
        if (s.seq || s.done) {
            const float k = s.seq ? (t >= kIgnition ? 0.13f : 0.22f) : 0.3f;
            tint = {g_wallGlow.x * k * 0.75f, g_wallGlow.y * k * 0.7f, g_wallGlow.z * k * 1.15f};
        }
        wall->emissiveColor = tint;
    }
    for (const Rig& rig : g_rigs) {
        rig.node->active = lit;
        if (rig.node->light) {
            rig.node->light->intensity = rig.intensity;
            rig.node->light->color = rig.color;
        }
    }
    if (s.seq) CinemaLights(t);
    if (s.flashOwned) {
        s.flash -= dt / 0.6f;
        if (s.flash <= 0.0f) {
            s.flash = 0.0f;
            s.flashOwned = false;
            ScreenFlash::Set({0.0f, 0.0f, 0.0f}, 0.0f);
        } else {
            ScreenFlash::Set({1.0f, 0.2f, 0.12f}, s.flash);
        }
    }
}

int OrderOf(const std::string& name) {
    size_t end = name.size();
    if (name.size() > 4 && name.compare(name.size() - 4, 4, "_Eje") == 0) end -= 4;
    size_t start = end;
    while (start > 0 && std::isdigit(static_cast<unsigned char>(name[start - 1]))) --start;
    return start < end ? std::stoi(name.substr(start, end - start)) : 0;
}

void AddPart(GameObject& node, Move move, float amount, float at, float span, float delay) {
    const float base = move == Move::Turn ? node.transform.rotation[0]
                                          : node.transform.position[move == Move::SlideX ? 0 : 2];
    g_parts.push_back({&node, move, amount, at + delay * static_cast<float>(OrderOf(node.name)), span, base, 0.0f});
}

void CollectParts(GameObject& node) {
    const std::string& n = node.name;
    const auto has = [&n](const char* part) { return n.find(part) != std::string::npos; };
    const bool pivot = n.size() > 4 && n.compare(n.size() - 4, 4, "_Eje") == 0;
    const bool accelerator = n.rfind("Acelerador_", 0) == 0;
    const bool extreme = n.rfind("Extremo_", 0) == 0;
    const bool axial = n.rfind("Inyector_Axial.", 0) == 0 || n.rfind("Inyector_Cenital.", 0) == 0;
    if (accelerator && !pivot && has(".PetaloGuia.")) AddPart(node, Move::SlideZ, 1.2f, 9.6f, 4.0f, 0.1f);
    if (accelerator && !pivot && has(".PetaloBase.")) AddPart(node, Move::SlideZ, 1.35f, 19.2f, 3.6f, 0.09f);
    if (extreme && !pivot && has(".Capsula.")) AddPart(node, Move::SlideX, 1.2f, 24.0f, 2.4f, 0.08f);
    if (accelerator && has(".Deposito.")) AddPart(node, Move::SlideX, -1.6f, 38.4f, 1.8f, 0.2f);
    if (accelerator && has(".Tubo.1")) AddPart(node, Move::SlideX, 1.6f, 43.2f, 4.8f, 0.0f);
    if (accelerator && !pivot && has(".Pala.")) AddPart(node, Move::Turn, -68.0f, 48.0f, 8.4f, 0.0f);
    if (axial && !pivot && has(".Anclaje.")) AddPart(node, Move::SlideZ, 0.8f, 57.6f, 1.2f, 0.12f);
    if (axial && pivot && has(".Aro.")) AddPart(node, Move::SlideX, 0.7f, 59.4f, 2.4f, 0.4f);
    for (const auto& child : node.children) {
        if (child) CollectParts(*child);
    }
}

void UpdateParts(float dt) {
    const Sim& s = g_s;
    const float t = s.seq ? static_cast<float>(SequenceTime()) : (s.done ? kSequenceEnd : 0.0f);
    const float since = t - kIgnition;
    const float kick = s.seq && since >= 0.0f ? 0.14f * std::exp(-4.0f * since) * std::sin(16.0f * since) : 0.0f;
    const float ease = 1.0f - std::exp(-12.0f * dt);
    for (Part& part : g_parts) {
        const float goal = Smooth((t - part.at) / part.span);
        part.now += (goal - part.now) * ease;
        const float value = part.base + part.amount * (part.now + kick * goal);
        if (part.move == Move::Turn) {
            part.node->transform.rotation[0] = value;
        } else {
            part.node->transform.position[part.move == Move::SlideX ? 0 : 2] = value;
        }
    }
}

void CollectLamps(GameObject& node) {
    MaterialCache* materials = SceneService::Materials();
    for (const auto& sub : node.submeshMaterials) {
        if (!materials || sub.materialName.rfind("led_", 0) != 0) continue;
        dx::XMFLOAT3 lo{}, hi{};
        const Material* source = materials->GetMutable(L"Assets/Materials/mapa2/" + Utf8ToWide(sub.materialName) + L".strmat");
        if (!source || !SubtreeBoundsWorld(node, lo, hi)) continue;
        const float x = 0.5f * (lo.x + hi.x);
        const float y = 0.5f * (lo.y + hi.y) - kAxisY;
        const float z = 0.5f * (lo.z + hi.z) - kAxisZ;
        int zone = 0;
        if (node.name.rfind("Inyector_Axial.", 0) == 0 || node.name.rfind("Inyector_Cenital.", 0) == 0) {
            zone = 1;
        } else if (node.name.rfind("Inyector_", 0) == 0) {
            zone = 2;
        }
        const float around = std::atan2(z, y) / dx::XM_2PI + 0.5f;
        g_leds.push_back({&node, sub.materialName, source->emissiveColor, Clamp01((42.0f - std::fabs(x)) / 29.0f), around, zone});
    }
    for (const auto& child : node.children) {
        if (child) CollectLamps(*child);
    }
}

float Frac(float v) { return v - std::floor(v); }

float LampLevel(const Lamp& led, float t) {
    if (t < 9.6f || (t >= kSilence && t < kIgnition)) return 0.0f;
    if (t >= kIgnition) {
        const float snap = 0.9f + 0.6f * std::exp(-2.2f * (t - kIgnition));
        if (t < 72.0f) return snap;
        if (led.zone != 0) return 1.0f;
        if (t < 76.8f) return 0.2f + 1.8f * std::exp(-5.0f * Frac((t - 72.0f) / 1.2f - led.around - led.along * 0.5f));
        if (t < 86.4f) return 0.6f + 1.4f * std::exp(-4.0f * Frac((t - 76.8f) / 2.4f - (1.0f - led.along) * 0.8f));
        return 1.0f;
    }
    if (led.zone == 2) return 0.0f;
    if (led.zone == 1) return t < 57.6f ? 0.0f : 0.1f + 1.4f * std::exp(-6.0f * Frac((t - 57.6f) / kBeat));
    if (t < 9.6f + 16.0f * led.along) return 0.0f;
    float cycles = (t - 9.6f) / 1.2f;
    if (t >= 28.8f) cycles = 16.0f + (t - 28.8f) / kBeat;
    if (t >= 57.6f && !Settings::ReduceFlashing()) cycles += 0.185f * (t - 57.6f) * (t - 57.6f);
    float level = 0.1f + 1.9f * std::exp(-6.0f * Frac(cycles - led.along * 0.8f));
    if (t >= 48.0f && t < 57.6f) level = 0.35f * level + 1.9f * std::exp(-7.0f * Frac((t - 48.0f) / 1.2f - led.around));
    return level;
}

void UpdateLamps() {
    const Sim& s = g_s;
    if (!s.seq) return;
    const float t = static_cast<float>(SequenceTime());
    for (const Lamp& led : g_leds) {
        if (Material* m = SceneService::UniqueMaterial(*led.node, led.slot)) {
            const float level = LampLevel(led, t);
            m->emissiveColor = {led.glow.x * level, led.glow.y * level, led.glow.z * level};
        }
    }
}

void CollectSpins(GameObject& node) {
    const std::string& n = node.name;
    const auto ends = [&n](const char* tail) {
        const size_t len = std::strlen(tail);
        return n.size() >= len && n.compare(n.size() - len, len, tail) == 0;
    };
    const bool accelerator = n.rfind("Acelerador_", 0) == 0;
    const bool extreme = n.rfind("Extremo_", 0) == 0;
    bool shared = false;
    if (accelerator && (ends(".Helice") || ends(".EngraneBase.0") || ends(".EngraneBase.1") ||
                        ((n.find(".PetaloBase.") != std::string::npos || n.find(".PetaloGuia.") != std::string::npos) && ends("_Eje")))) {
        shared = true;
    }
    const bool pod = extreme && n.find(".Capsula.") != std::string::npos && ends("_Eje");
    if (shared) {
        // Los ejes de los petalos traen 180 grados en Y: con ese giro el eje X
        // que se anima queda apuntando al reves, asi que sumarle angulo los
        // hace girar contra el resto de la maquina y chocar con ella.
        const bool flipped = std::fabs(node.transform.rotation[1]) > 90.0f;
        float sign = -1.0f;
        if (flipped) sign = -sign;
        g_spins.push_back({&node, node.transform.rotation[0], sign, 1, 0.0f, 0.0f, true});
    } else if (pod) {
        g_spins.push_back({&node, node.transform.rotation[0], ((n.find("_Der") != std::string::npos) != (std::fabs(node.transform.rotation[1]) > 90.0f)) ? -120.0f : 120.0f, 4, 0.0f, 0.0f, false});
    } else if (n.rfind("Inyector_", 0) == 0 && ends(".Rotor")) {
        g_spins.push_back({&node, node.transform.rotation[0], 340.0f, 4, 0.0f, 0.0f, false});
    } else if (accelerator && n.find(".Anillo.") != std::string::npos) {
        g_spins.push_back({&node, node.transform.rotation[0], (n.back() - '0') % 2 ? -150.0f : 150.0f, 1, 0.0f, 0.0f, false});
    } else if (accelerator && n.find(".Bobina.") != std::string::npos) {
        g_spins.push_back({&node, node.transform.rotation[0], (n.back() - '0') % 2 ? -120.0f : 120.0f, 3, 0.0f, 0.0f, false});
    } else if (extreme && n.find(".Anillo") != std::string::npos) {
        g_spins.push_back({&node, node.transform.rotation[0], ends("11") ? 40.0f : -40.0f, 1, 0.0f, 0.0f, false});
    }
    for (const auto& child : node.children) {
        if (child) CollectSpins(*child);
    }
}

void UpdateMachine(float dt) {
    const Sim& s = g_s;
    const float t = s.seq ? static_cast<float>(SequenceTime()) : 0.0f;
    const float field = s.drive * (s.seq ? Curve(kDrive, t) : std::pow(std::clamp(s.B / kNominalTesla, 0.0f, 1.0f), 0.6f));
    const bool stop = (s.seq && t >= kSilence && t < kIgnition) || (s.done && s.drive <= 0.01f);
    const float ease = 1.0f - std::exp((stop ? -18.0f : -1.6f) * dt);
    static float sharedNow = 0.0f;
    static float sharedAngle = 0.0f;
    sharedNow += ((s.notch >= 1 ? kShaftSpeed * field : 0.0f) - sharedNow) * ease;
    sharedAngle = std::fmod(sharedAngle + sharedNow * dt, 360.0f);
    for (Spin& spin : g_spins) {
        if (spin.shared) {
            spin.node->transform.rotation[0] = spin.base + spin.speed * sharedAngle;
            continue;
        }
        const float goal = s.notch >= spin.minNotch ? spin.speed * field : 0.0f;
        spin.now += (goal - spin.now) * ease;
        spin.angle = std::fmod(spin.angle + spin.now * dt, 360.0f);
        spin.node->transform.rotation[0] = spin.base + spin.angle;
    }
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

void UpdateGuide() {
    g_place.clear();
    g_targetBox.clear();
    g_targetNode.clear();
    if (!fase1::Done() || g_s.seq || g_s.done) return;
    for (const Check& c : g_checks) {
        if (!c.ok) {
            g_targetBox = c.box;
            g_targetNode = c.node;
            break;
        }
    }
    if (g_targetBox.empty()) {
        g_targetBox = "Mesa_Encendido";
        g_targetNode = "Fase2_Excitacion";
    }
    g_place = PlaceFor(g_targetBox);
    SetMapButtonGlow(!g_place.empty());
}

bool Project(const dx::XMMATRIX& vp, const dx::XMFLOAT3& p, float w, float h, float& sx, float& sy) {
    const dx::XMVECTOR c = dx::XMVector4Transform(dx::XMVectorSet(p.x, p.y, p.z, 1.0f), vp);
    const float cw = dx::XMVectorGetW(c);
    if (cw <= 0.001f) return false;
    sx = (dx::XMVectorGetX(c) / cw * 0.5f + 0.5f) * w;
    sy = (0.5f - dx::XMVectorGetY(c) / cw * 0.5f) * h;
    return true;
}

void Gold(UiDrawList& ui, float x0, float y0, float x1, float y1) {
    const float pulse = 0.5f + 0.5f * std::sin(g_clock * 3.6f);
    const UiColor line{1.0f, 0.80f, 0.30f, 0.45f + 0.55f * pulse};
    ui.AddRect(UiRect{x0, y0, x1 - x0, y1 - y0}, UiColor{1.0f, 0.74f, 0.20f, 0.05f + 0.10f * pulse});
    const float len = std::max(3.0f, std::min(x1 - x0, y1 - y0) * 0.35f);
    for (int i = 0; i < 4; ++i) {
        const float cx = (i & 1) ? x1 : x0;
        const float cy = (i & 2) ? y1 : y0;
        const bool right = (i & 1) != 0;
        const bool down = (i & 2) != 0;
        ui.AddRect(UiRect{right ? cx - len : cx, down ? cy - 1.0f : cy, len, 1.0f}, line);
        ui.AddRect(UiRect{right ? cx - 1.0f : cx, down ? cy - len : cy, 1.0f, len}, line);
    }
}

std::string BoxLabel(const std::string& name) {
    std::string out = name;
    for (char& c : out) c = c == '_' ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

void DrawGuide(float dt) {
    if (g_toast.left > 0.0f) g_toast.left -= dt;
    if (g_hintLeft > 0.0f) g_hintLeft -= dt;
    const bool playing = !GameFlow::Paused() && GameFlow::Current() == GameFlow::Stage::Playing && !Views::Cinematic();
    GameObject* guideOwner = FindByPath(SceneService::MutableRoots(), "Mandos");
    if (guideOwner && fase1::Done()) ghost_frame::ShowGuide(*guideOwner, nullptr);
    if (!playing || !fase1::Done()) return;

    UiDrawList& ui = UiService::Frame();
    const float w = UiService::Width();
    const float h = UiService::Height();
    const UiColor gold{1.0f, 0.80f, 0.30f, 1.0f};
    const UiColor green{0.45f, 1.0f, 0.55f, 1.0f};

    const bool preparing = !g_s.seq && !g_s.done;
    const GameObject* camera = FindActiveCamera(SceneService::Roots());
    bool guided = false;
    if (preparing && guideOwner && !view_travel::Busy() && !g_targetBox.empty()) {
        const GameObject* guideTarget = nullptr;
        const GameObject* box = focusnav::FindBox(g_targetBox);
        const std::string& current = Views::Current();
        if (current == g_targetBox) {
            if (!g_targetNode.empty()) guideTarget = Mando(g_targetNode);
        } else if (box && box->parent && box->parent->name == current) {
            guideTarget = box;
        }
        if (guideTarget) guided = ghost_frame::ShowGuide(*guideOwner, guideTarget);
    }
    if (!guided && preparing && !g_targetNode.empty() && camera && camera->camera && !view_travel::Busy() && h > 0.0f &&
        Views::Current() == g_targetBox) {
        if (const GameObject* node = Mando(g_targetNode)) {
            const dx::XMMATRIX vp = ComputeGameCameraView(*camera) *
                                    ComputeGameCameraProjection(*camera->camera, ProjectType::Project3D, w / h);
            const dx::XMFLOAT3 p = ComputeWorldPosition(*node);
            const dx::XMMATRIX cam = ComputeWorldMatrix(*camera);
            dx::XMFLOAT3 right{};
            dx::XMStoreFloat3(&right, dx::XMVector3Normalize(cam.r[0]));
            const float radius = 0.06f;
            const dx::XMFLOAT3 q{p.x + right.x * radius, p.y + right.y * radius, p.z + right.z * radius};
            float cx = 0, cy = 0, rx = 0, ry = 0;
            if (Project(vp, p, w, h, cx, cy) && Project(vp, q, w, h, rx, ry)) {
                const float r = std::max(7.0f, std::fabs(rx - cx) * 1.4f);
                Gold(ui, cx - r, cy - r, cx + r, cy + r);
            }
        }
    }

    std::string route;
    if (preparing && !g_targetBox.empty() && camera && camera->camera && !view_travel::Busy() && h > 0.0f) {
        if (const GameObject* box = focusnav::FindBox(g_targetBox)) {
            const std::string group = box->parent ? box->parent->name : std::string();
            const std::string& current = Views::Current();
            if (current == group && current != g_targetBox) {
                const dx::XMMATRIX vp = ComputeGameCameraView(*camera) *
                                        ComputeGameCameraProjection(*camera->camera, ProjectType::Project3D, w / h);
                const dx::XMMATRIX m = ComputeWorldMatrix(*box);
                float lx = 1e9f, ly = 1e9f, hx = -1e9f, hy = -1e9f;
                bool ok = true;
                for (int i = 0; i < 8 && ok; ++i) {
                    const dx::XMVECTOR local = dx::XMVectorSet((i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f, (i & 4) ? 0.5f : -0.5f, 1.0f);
                    dx::XMFLOAT3 q{};
                    dx::XMStoreFloat3(&q, dx::XMVector3TransformCoord(local, m));
                    float sx = 0, sy = 0;
                    if (!Project(vp, q, w, h, sx, sy)) {
                        ok = false;
                        break;
                    }
                    lx = std::min(lx, sx);
                    hx = std::max(hx, sx);
                    ly = std::min(ly, sy);
                    hy = std::max(hy, sy);
                }
                if (ok && !guided) Gold(ui, lx, ly, hx, hy);
            } else if (current != g_targetBox) {
                const GameObject* here = focusnav::FindBox(current);
                if (here && here->parent && here->parent->name == group) route = "ARROWS A / D: " + BoxLabel(g_targetBox);
            }
        }
    }

    float y = SafeArea::Get().top + 7.0f;
    const float xr = w - 6.0f;

    if (!route.empty()) {
        chip::DrawRight(ui, xr, y, route, gold, 0.9f);
        y += chip::kHeight + 4.0f;
    }

    if (preparing) {
        int closed = 0;
        for (const Check& c : g_checks) closed += c.ok ? 1 : 0;
        const bool all = closed == static_cast<int>(g_checks.size());
        chip::DrawRight(ui, xr, y, "INTERLOCKS " + std::to_string(closed) + "/" + std::to_string(g_checks.size()),
                        all ? green : gold, 0.8f);
        y += chip::kHeight + 4.0f;
    } else if (g_s.done && g_hintLeft > 0.0f) {
        chip::DrawRight(ui, xr, y, "PHASE 2 COMPLETE", gold, std::min(1.0f, g_hintLeft));
        y += chip::kHeight + 4.0f;
    }

    if (g_toast.left > 0.0f && !g_toast.text.empty()) {
        const UiColor c = g_toast.good ? green : UiColor{1.0f, 0.45f, 0.35f, 1.0f};
        chip::DrawRight(ui, xr, y, g_toast.text, c, std::min(1.0f, g_toast.left));
    }
}

const UiColor kHead{0.45f, 0.85f, 1.0f, 1.0f};
const UiColor kOk{0.45f, 1.0f, 0.55f, 1.0f};
const UiColor kBad{1.0f, 0.4f, 0.32f, 1.0f};
const UiColor kDim{0.62f, 0.7f, 0.78f, 1.0f};
const UiColor kWarn{1.0f, 0.80f, 0.30f, 1.0f};
const UiColor kFrame{0.35f, 0.5f, 0.62f, 1.0f};

constexpr float kInductance = 0.0987f;
constexpr float kVacuumPermeability = 1.2566371e-6f;
constexpr float kBendRadius = 2804.0f;

void Put(UiDrawList& ui, float x, float y, const std::string& text, const UiColor& color, int scale = 1) {
    ui.AddText(x, y, text, color, scale);
}

void PutRight(UiDrawList& ui, float right, float y, const std::string& text, const UiColor& color) {
    ui.AddText(right - static_cast<float>(MeasureTextWidth(text, 1)), y, text, color, 1);
}

template <typename... Args>
std::string Format(const char* pattern, Args... args) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), pattern, args...);
    return buf;
}

void Fill(UiDrawList& ui, float x, float y, float w, float h, const UiColor& color) {
    ui.AddRect(UiRect{x, y, w, h}, color);
}

float CoilKiloAmps() { return g_s.B / kTeslaPerKa; }

float RampAmpsPerSecond() { return g_s.frozen ? 0.0f : g_s.dB / kTeslaPerKa * 1000.0f; }

float StoredMegaJoules() {
    const float amps = CoilKiloAmps() * 1000.0f;
    return 0.5f * kInductance * amps * amps * 1e-6f;
}

float FieldMegaPascals() { return g_s.B * g_s.B / (2.0f * kVacuumPermeability) * 1e-6f; }

float BeamTeV() { return 0.299792f * g_s.B * kBendRadius * 0.001f; }

int ChecksClosed() {
    if (g_s.seq || g_s.done) return static_cast<int>(g_checks.size());
    int closed = 0;
    for (const Check& c : g_checks) closed += c.ok ? 1 : 0;
    return closed;
}

UiColor Blink(const UiColor& color) {
    return std::fmod(g_clock, 0.9f) < 0.6f ? color : UiColor{color.r * 0.45f, color.g * 0.45f, color.b * 0.45f, 1.0f};
}

std::string NextAction() {
    const Sim& s = g_s;
    if (s.done) return "FIELD LOCKED";
    if (s.seq) return "SEQUENCE RUNNING";
    for (const Check& c : g_checks) {
        if (c.ok) continue;
        const auto is = [&c](const char* head) { return c.label.rfind(head, 0) == 0; };
        if (is("SUPPLY")) return "CLOSE SWITCHES";
        if (is("BANK")) {
            if (!s.group) return "RECTIFIER ON";
            if (!s.charge) return "TURN CHARGE";
            return Format("CHARGING %d S", static_cast<int>(std::ceil((kBankReady - s.bank) / kChargeRate)));
        }
        if (is("BUS")) return Voltage() < 1.0f ? "TAP UP" : "TAP DOWN";
        if (is("TRANSFER")) return "CLOSE TRANSFER";
        if (is("POWER SPLIT")) return "MAG3 RF0 COOL2";
        if (is("SECTORS")) return "TUNE SECTORS";
        if (is("PROTECTION")) return "PRESS REARM";
        if (is("EMERGENCY")) return "CHECK EMERGENCY";
        return "CHECK COOLING";
    }
    return "PULL EXCITATION";
}

void Action(UiDrawList& ui, float x, float y) {
    const bool ready = g_s.done || (!g_s.seq && AllOk());
    Put(ui, x, y, "> " + NextAction(), ready ? kOk : Blink(kWarn));
}

void VoltGauge(UiDrawList& ui, float x, float y, float w) {
    const auto at = [x, w](float v) { return x + w * Clamp01((v - 0.9f) / 0.2f); };
    ui.AddRectOutline(UiRect{x, y, w, 7.0f}, kFrame, 1.0f);
    Fill(ui, at(1.0f - kBandHalf), y + 1.0f, at(1.0f + kBandHalf) - at(1.0f - kBandHalf), 5.0f, UiColor{0.16f, 0.45f, 0.24f, 1.0f});
    if (PowerOn()) Fill(ui, std::floor(at(Voltage())) - 1.0f, y - 1.0f, 2.0f, 9.0f, std::fabs(Voltage() - 1.0f) <= kBandHalf ? kOk : kBad);
}

void BankGauge(UiDrawList& ui, float x, float y, float w) {
    ui.AddRectOutline(UiRect{x, y, w, 7.0f}, kFrame, 1.0f);
    Fill(ui, x + 1.0f, y + 1.0f, (w - 2.0f) * Clamp01(g_s.bank), 5.0f, g_s.bank >= kBankReady ? kOk : kWarn);
    Fill(ui, x + std::floor(w * kBankReady), y - 1.0f, 1.0f, 9.0f, kDim);
}

std::string BankState() {
    if (g_s.bank >= kBankReady) return "OK";
    if (g_s.group && g_s.charge && PowerOn()) return Format("%d S", static_cast<int>(std::ceil((kBankReady - g_s.bank) / kChargeRate)));
    return g_s.dump > 0.0f ? "DUMP" : "IDLE";
}

void PaintPower(UiDrawList& ui, int width, int height) {
    const Sim& s = g_s;
    const float right = static_cast<float>(width - 4);
    const bool live = PowerOn();
    const bool busOk = live && std::fabs(Voltage() - 1.0f) <= kBandHalf;
    const std::string bus = live ? Format("BUS %.3f", Voltage()) : "BUS DEAD";
    const std::string bank = Format("BANK %d%%", static_cast<int>(s.bank * 100.0f));
    const int total = s.split[0] + s.split[1] + s.split[2];
    const std::string xfer = s.transfer ? "XFER SHUT" : "XFER OPEN";
    const std::string tap = Format("TAP %d", s.tap + 1);
    const UiColor split = SplitOk() ? kOk : (total > kBudget ? kBad : kWarn);
    if (width >= 140) {
        Put(ui, 4.0f, 2.0f, "POWER BUS", kHead);
        PutRight(ui, right, 2.0f, Format("LOAD %.1f U", LoadTotal()), kDim);
        Put(ui, 4.0f, 11.0f, bus, busOk ? kOk : kBad);
        VoltGauge(ui, 64.0f, 11.0f, 52.0f);
        PutRight(ui, right, 11.0f, tap, kDim);
        Put(ui, 4.0f, 20.0f, bank, s.bank >= kBankReady ? kOk : kWarn);
        BankGauge(ui, 64.0f, 20.0f, 52.0f);
        PutRight(ui, right, 20.0f, BankState(), kDim);
        Put(ui, 4.0f, 29.0f, Format("SPLIT MAG%d RF%d COOL%d", s.split[0], s.split[1], s.split[2]), split);
        PutRight(ui, right, 29.0f, Format("%d/%d", total, kBudget), split);
        Put(ui, 4.0f, 38.0f, xfer, s.transfer ? kOk : kDim);
        PutRight(ui, right, 38.0f, s.armed ? "QPS ARMED" : "QPS OFF", s.armed ? kOk : kWarn);
        Action(ui, 4.0f, static_cast<float>(height - 9));
    } else {
        Put(ui, 4.0f, 3.0f, "POWER BUS", kHead);
        Put(ui, 4.0f, 14.0f, bus, busOk ? kOk : kBad);
        PutRight(ui, right, 14.0f, tap, kDim);
        VoltGauge(ui, 4.0f, 23.0f, right - 4.0f);
        Put(ui, 4.0f, 33.0f, bank, s.bank >= kBankReady ? kOk : kWarn);
        PutRight(ui, right, 33.0f, BankState(), kDim);
        BankGauge(ui, 4.0f, 42.0f, right - 4.0f);
        Put(ui, 4.0f, 53.0f, Format("SPLIT %d/%d/%d", s.split[0], s.split[1], s.split[2]), split);
        PutRight(ui, right, 53.0f, Format("%d/%d", total, kBudget), split);
        Put(ui, 4.0f, 63.0f, xfer, s.transfer ? kOk : kDim);
        Action(ui, 4.0f, static_cast<float>(height - 10));
    }
}

void Trace(UiDrawList& ui, float x, float y, float w, float h) {
    const float target = g_s.excite ? kAmps[g_s.lever] * kTeslaPerKa : 0.0f;
    const bool zoom = g_s.lever > 0 || g_s.done;
    const float low = zoom ? target - 1.0f : 0.0f;
    const float high = zoom ? target + 1.0f : 9.5f;
    const auto at = [=](float v) { return std::floor(y + h - 2.0f - (h - 3.0f) * Clamp01((v - low) / (high - low))); };
    ui.AddRectOutline(UiRect{x, y, w, h}, kFrame, 1.0f);
    if (zoom) {
        for (float px = x + 2.0f; px < x + w - 2.0f; px += 4.0f) Fill(ui, px, at(target), 2.0f, 1.0f, kOk);
    }
    const int room = static_cast<int>(w) - 2;
    const int count = static_cast<int>(g_trace.size());
    const int shown = std::min(count, room);
    float last = 0.0f;
    for (int i = 0; i < shown; ++i) {
        const float now = at(g_trace[static_cast<size_t>(count - shown + i)]);
        const float from = i == 0 ? now : last;
        Fill(ui, x + 1.0f + static_cast<float>(room - shown + i), std::min(from, now), 1.0f, std::fabs(now - from) + 1.0f, kWarn);
        last = now;
    }
}

void PaintMagnet(UiDrawList& ui, int width, int height) {
    const Sim& s = g_s;
    const float right = static_cast<float>(width - 4);
    Put(ui, 4.0f, 2.0f, "DIPOLE 8.33 T NBTI", kHead);
    for (int k = 0; k < kNotches; ++k) {
        const float x = right - 44.0f + 9.0f * static_cast<float>(k);
        ui.AddRectOutline(UiRect{x, 2.0f, 8.0f, 6.0f}, kFrame, 1.0f);
        if (s.stable > k || s.frozen) Fill(ui, x + 1.0f, 3.0f, 6.0f, 4.0f, kOk);
        else if (s.lever == k + 1) Fill(ui, x + 1.0f, 3.0f, 6.0f, 4.0f, Blink(kWarn));
    }
    Put(ui, 4.0f, 11.0f, Format("%.2f T", s.B), s.frozen ? kOk : kWarn, 2);
    Put(ui, 86.0f, 11.0f, Format("I %.2f KA", CoilKiloAmps()), kDim);
    Put(ui, 86.0f, 20.0f, Format("%+.0f A/S", RampAmpsPerSecond()), kDim);
    Trace(ui, 4.0f, 29.0f, 100.0f, 20.0f);
    Put(ui, 110.0f, 31.0f, Format("E %.2f MJ", StoredMegaJoules()), kDim);
    Put(ui, 110.0f, 40.0f, Format("P %.1f MPA", FieldMegaPascals()), kDim);
    if (height < 70) return;
    Put(ui, 4.0f, 52.0f, Format("COIL %+.1f V", kInductance * RampAmpsPerSecond()), kDim);
    PutRight(ui, right, 52.0f, Format("HEAT +%.2f K", MagnetHeat()), kDim);
    Put(ui, 4.0f, 61.0f, Format("BEAM %.2f TEV/C", BeamTeV()), s.frozen ? kOk : kDim);
    PutRight(ui, right, 61.0f, "R 2804 M", kDim);
    Put(ui, 4.0f, 70.0f, "L1", s.excite ? kOk : kDim);
    Put(ui, 22.0f, 70.0f, "L2", s.stable == kNotches ? kOk : kDim);
    Put(ui, 40.0f, 70.0f, "L3", s.frozen ? kOk : kDim);
    PutRight(ui, right, 70.0f, Format("INTERLOCKS %d/%d", ChecksClosed(), static_cast<int>(g_checks.size())),
             AllOk() ? kOk : kWarn);
}

void PaintCryo(UiDrawList& ui, int width) {
    const float right = static_cast<float>(width - 4);
    const float temp = fase1::Temperature();
    const bool held = fase1::CryoHolding();
    const UiColor state = !held || temp > kHoldTemp ? kBad : (temp > kColdTemp && !g_s.excite ? kWarn : kOk);
    Put(ui, 4.0f, 2.0f, "HE II CRYOSTAT", kHead);
    PutRight(ui, right, 2.0f, held ? "1.3 BAR" : "NOT HELD", held ? kDim : Blink(kBad));
    Put(ui, 4.0f, 11.0f, Format("%.2f K", temp), state, 2);
    PutRight(ui, right, 11.0f, "TO LAMBDA 2.17", kDim);
    PutRight(ui, right, 20.0f, Format("%+d mK", static_cast<int>(std::lround((kHoldTemp - temp) * 1000.0f))), state);
    const auto at = [right](float t) { return 4.0f + (right - 4.0f) * Clamp01((t - 1.8f) / 0.5f); };
    ui.AddRectOutline(UiRect{4.0f, 28.0f, right - 4.0f, 5.0f}, kFrame, 1.0f);
    Fill(ui, 5.0f, 29.0f, std::max(0.0f, at(temp) - 6.0f), 3.0f, state);
    Fill(ui, at(kHoldTemp), 27.0f, 1.0f, 7.0f, kBad);
    const bool peakOk = PredictedPeak() <= kPredictLimit;
    Fill(ui, at(PredictedPeak()), 27.0f, 1.0f, 7.0f, peakOk ? kWarn : Blink(kBad));
    Put(ui, 4.0f, 35.0f, Format("PEAK AT 8.33 T %.2f K", PredictedPeak()), peakOk ? kDim : kBad);
    const bool pumps = fase1::PumpFlow(2) >= 3 && fase1::PumpFlow(3) >= 3;
    Put(ui, 4.0f, 43.0f, Format("PUMP3 MARK %d  PUMP4 MARK %d", fase1::PumpFlow(2), fase1::PumpFlow(3)), pumps ? kDim : kWarn);
}

void PaintInterlocks(UiDrawList& ui, int width) {
    static const char* const kShort[] = {"SUPPLY", "BANK", "BUS V", "XFER", "SPLIT", "SECTOR", "QPS", "EMERG", "CRYO"};
    const float right = static_cast<float>(width - 4);
    const bool all = AllOk();
    Put(ui, 4.0f, 2.0f, "INTERLOCK CHAIN", kHead);
    PutRight(ui, right, 2.0f, Format("%d/%d", ChecksClosed(), static_cast<int>(g_checks.size())), all ? kOk : kWarn);
    for (size_t i = 0; i < g_checks.size() && i < 9; ++i) {
        const float x = 4.0f + 60.0f * static_cast<float>(i % 3);
        const float y = 12.0f + 9.0f * static_cast<float>(i / 3);
        const bool ok = g_checks[i].ok || g_s.seq || g_s.done;
        Fill(ui, x, y + 1.0f, 4.0f, 4.0f, ok ? kOk : Blink(kBad));
        Put(ui, x + 7.0f, y, kShort[i], ok ? kDim : kBad);
    }
    Action(ui, 4.0f, 41.0f);
}

void PaintOverview(UiDrawList& ui, int width, int height) {
    const Sim& s = g_s;
    const float right = static_cast<float>(width - 4);
    Put(ui, 4.0f, 2.0f, "PHASE 2  MAGNET EXCITATION", kHead);
    PutRight(ui, right, 2.0f, Format("%d/%d", ChecksClosed(), static_cast<int>(g_checks.size())), AllOk() ? kOk : kWarn);
    const std::string names[5] = {"BANK", "BUS", "XFER", "kA", "FIELD"};
    const std::string values[5] = {Format("%d%%", static_cast<int>(s.bank * 100.0f)), Format("%.3f", Voltage()),
                                   s.transfer ? "SHUT" : "OPEN", Format("%.2f", CoilKiloAmps()), Format("%.2fT", s.B)};
    const bool good[5] = {s.bank >= kBankReady || s.seq || s.done, PowerOn() && std::fabs(Voltage() - 1.0f) <= kBandHalf,
                          s.transfer, s.excite && s.stable > 0, s.frozen};
    const float cell = std::floor((right - 4.0f) / 5.0f);
    for (int i = 0; i < 5; ++i) {
        const float x = 4.0f + cell * static_cast<float>(i);
        ui.AddRectOutline(UiRect{x, 12.0f, cell - 3.0f, 20.0f}, good[i] ? kOk : kFrame, 1.0f);
        Put(ui, x + 3.0f, 14.0f, names[i], kDim);
        Put(ui, x + 2.0f, 23.0f, values[i], good[i] ? kOk : kWarn);
        if (i < 4) Fill(ui, x + cell - 3.0f, 21.0f, 3.0f, 2.0f, good[i] ? kOk : kFrame);
    }
    const float temp = fase1::Temperature();
    Put(ui, 4.0f, 35.0f, Format("HE II %.2f K", temp), temp <= kHoldTemp ? kOk : kBad);
    PutRight(ui, right, 35.0f, Format("MARGIN %+d mK", static_cast<int>(std::lround((kHoldTemp - temp) * 1000.0f))), kDim);
    Action(ui, 4.0f, static_cast<float>(height - 10));
}
std::string CoolingAction() {
    const Sim& s = g_s;
    for (int i = 0; i < 4; ++i) {
        if (fase1::PumpTripped(i)) return Format("P%d TRIPPED", i + 1);
    }
    std::string hot;
    float left = 1e9f;
    for (int i = 0; i < 4; ++i) {
        if (!fase1::PumpRunning(i) || fase1::PumpFlow(i) != 4) continue;
        hot += Format("P%d ", i + 1);
        left = std::min(left, fase1::PumpTripSeconds(i));
    }
    if (!hot.empty()) return hot + Format("TRIP IN %d S", static_cast<int>(std::ceil(left)));
    for (int i = 0; i < 4; ++i) {
        if (!fase1::PumpRunning(i)) return Format("START PUMP %d", i + 1);
    }
    for (int i = 2; i < 4; ++i) {
        if (fase1::PumpFlow(i) < 2) return Format("PUMP %d TO M3", i + 1);
    }
    for (int i = 0; i < 3; ++i) {
        if (!fase1::ValveOpen(i)) return Format("OPEN VALVE %d", i + 1);
    }
    if (!fase1::CryoHolding()) return "HELIUM TO NOTCH 3";
    if (s.split[2] < 2) return "SPLIT COOL 2";
    if (s.seq || s.done) return fase1::Temperature() > kWarnTemp ? "PUMPS 3+4 TO M4" : "COOLING HOLDS";
    if (fase1::Temperature() > kColdTemp) return "WAIT FOR 1.95 K";
    if (PredictedPeak() > kPredictLimit) return "MORE COOLING FLOW";
    return "COOLING READY";
}

void PaintCooling(UiDrawList& ui, int width, int height) {
    const float right = static_cast<float>(width - 4);
    const float temp = fase1::Temperature();
    Put(ui, 4.0f, 2.0f, "CRYO LOOP", kHead);
    PutRight(ui, right, 2.0f, Format("%.2f K", temp), fase1::CryoHolding() && temp <= kHoldTemp ? kOk : kBad);
    for (int i = 0; i < 4; ++i) {
        const float x = i % 2 ? 80.0f : 4.0f;
        const float y = 11.0f + 9.0f * static_cast<float>(i / 2);
        const float heat = std::min(1.0f, fase1::PumpHeat(i));
        if (fase1::PumpTripped(i)) {
            Put(ui, x, y, Format("P%d TRIP %d%%", i + 1, static_cast<int>(heat * 100.0f)), Blink(kBad));
        } else if (!fase1::PumpRunning(i)) {
            Put(ui, x, y, Format("P%d OFF", i + 1), kBad);
        } else {
            const UiColor color = heat > 0.7f ? kBad : (fase1::PumpFlow(i) == 4 || heat > 0.05f ? kWarn : kDim);
            Put(ui, x, y, Format("P%d M%d %d%%", i + 1, fase1::PumpFlow(i), static_cast<int>(heat * 100.0f)), color);
        }
    }
    for (int i = 0; i < 3; ++i) {
        const float x = 4.0f + 50.0f * static_cast<float>(i);
        const float level = fase1::TankLevel(i);
        if (fase1::ValveOpen(i)) {
            Put(ui, x, 29.0f, Format("V%d %d%%", i + 1, static_cast<int>(level * 100.0f)), level < 0.2f ? kWarn : kDim);
        } else {
            Put(ui, x, 29.0f, Format("V%d SHUT", i + 1), kBad);
        }
    }
    const bool peakOk = PredictedPeak() <= kPredictLimit;
    Put(ui, 4.0f, 38.0f, Format("PEAK %.2f K", PredictedPeak()), peakOk ? kDim : kBad);
    PutRight(ui, right, 38.0f, Format("COOL %d", g_s.split[2]), g_s.split[2] >= 2 ? kOk : kWarn);
    const std::string action = CoolingAction();
    const bool calm = action == "COOLING READY" || action == "COOLING HOLDS";
    Put(ui, 4.0f, static_cast<float>(height - 8), "> " + action, calm ? kOk : Blink(kWarn));
}
void DrawScreens() {
    if (!fase1::Done()) return;
    if (UiDrawList* ui = pantallas::Claim("Monitor2")) PaintCryo(*ui, 180);
    if (!g_s.done) {
        if (UiDrawList* ui = pantallas::Claim("Monitor4")) PaintInterlocks(*ui, 180);
    }
    int w = 0;
    int h = 0;
    if (!fase3::Done() && pantallas::Size("Pantalla_Imanes", w, h)) {
        if (UiDrawList* ui = pantallas::Claim("Pantalla_Imanes")) PaintMagnet(*ui, w, h);
    }
    if (pantallas::Size("Pantalla_Mesa_Refri", w, h)) {
        if (UiDrawList* ui = pantallas::Claim("Pantalla_Mesa_Refri")) PaintCooling(*ui, w, h);
    }
    for (const char* name : {"Pantalla_Mesa_Potencia", "Pantalla_Potencia"}) {
        if (!pantallas::Size(name, w, h)) continue;
        if (UiDrawList* ui = pantallas::Claim(name)) PaintPower(*ui, w, h);
    }
}

}

namespace anomaly::fase2 {

bool Owns(const std::string& name) {
    for (const char* owned : kOwned) {
        if (name == owned) return true;
    }
    return false;
}

void Init() {
    Shutdown();
    g_s = Sim{};
    g_later.clear();
    g_checks.clear();
    g_toast = Toast{};
    g_place.clear();
    g_targetBox.clear();
    g_targetNode.clear();
    g_hintLeft = 0.0f;
    g_clock = 0.0f;
    g_music = kInvalidVoice;
    g_loop = kInvalidVoice;
    g_rigs.clear();
    if (GameObject* lights = FindByPath(SceneService::MutableRoots(), "Luces")) {
        for (const auto& child : lights->children) {
            if (child && child->light && child->name.rfind("Acel_", 0) == 0) {
                g_rigs.push_back({child.get(), child->light->intensity,
                                  dx::XMFLOAT3{child->transform.position[0], child->transform.position[1], child->transform.position[2]},
                                  child->light->color});
            }
        }
    }
    g_spins.clear();
    g_parts.clear();
    g_leds.clear();
    g_trace.clear();
    g_traceClock = 0.0f;
    g_owner = FindByPath(SceneService::MutableRoots(), "Mandos");
    g_wallSaved = false;
    g_cinema = false;
    CinematicBars::Reset();
    if (GameObject* machine = FindByPath(SceneService::MutableRoots(), "Maquina")) {
        CollectSpins(*machine);
        CollectParts(*machine);
        CollectLamps(*machine);
    }
    BuildControls();
    g_checks = BuildChecks();
    g_ready = true;
    Log::Info(L"[f2] fase 2 lista: " + std::to_wstring(g_controls.size()) + L" mandos");
}

void Update(float dt) {
    if (!g_ready) return;
    if (GameFlow::Paused()) return;
    g_clock += dt;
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

    UpdateBank(dt);
    UpdateProtection();
    UpdateLoops();
    UpdatePhysics(dt);
    g_traceClock += std::min(dt, 0.25f);
    while (g_traceClock >= 0.08f) {
        g_traceClock -= 0.08f;
        g_trace.push_back(g_s.B);
        if (g_trace.size() > 120) g_trace.erase(g_trace.begin());
    }
    UpdateSequence(dt);
    g_checks = BuildChecks();
    UpdateLights(dt);
    UpdateMachine(dt);
    UpdateParts(dt);
    UpdateLamps();
    CinematicBars::Draw(dt);
    for (auto& animate : g_animators) animate(dt);
    DrawScreens();
    UpdateGuide();
    DrawGuide(dt);
}

void Shutdown() {
    if (g_s.seq) Views::SetCinematic(false);
    EndCinema();
    if (g_wallSaved) {
        if (Material* wall = WallMaterial()) wall->emissiveColor = g_wallGlow;
        g_wallSaved = false;
    }
    if (g_loop != kInvalidVoice) sfxfile::Stop(g_loop);
    g_loop = kInvalidVoice;
    StopHum();
    StopMusic();
    for (const auto& tagged : g_tagged) {
        GameWorld::Unregister(tagged.first);
        if (tagged.second) {
            auto& list = tagged.first->scripts;
            list.erase(std::remove(list.begin(), list.end(), std::string(kTag)), list.end());
        }
    }
    g_tagged.clear();
    g_animators.clear();
    g_controls.clear();
    for (const Rig& rig : g_rigs) rig.node->active = false;
    g_rigs.clear();
    for (const Spin& spin : g_spins) spin.node->transform.rotation[0] = spin.base;
    g_spins.clear();
    for (const Part& part : g_parts) {
        if (part.move == Move::Turn) {
            part.node->transform.rotation[0] = part.base;
        } else {
            part.node->transform.position[part.move == Move::SlideX ? 0 : 2] = part.base;
        }
    }
    g_parts.clear();
    g_leds.clear();
    g_later.clear();
    g_checks.clear();
    g_place.clear();
    if (g_ready) fase1::SetMagnetHeat(0.0f);
    g_ready = false;
}

void DrawMonitor(UiDrawList& ui) { PaintMagnet(ui, 180, 50); }

void DrawOverview(UiDrawList& ui, int width, int height) { PaintOverview(ui, width, height); }

int BestTap() {
    int best = 2;
    float bestError = 1e9f;
    for (int tap = 0; tap <= 4; ++tap) {
        const float error = std::fabs(kTapStep * static_cast<float>(tap - 2) - kLoadSag * LoadTotal());
        if (error < bestError) {
            bestError = error;
            best = tap;
        }
    }
    return best;
}

bool SkipPhase() {
    if (!g_ready || !fase1::Done() || g_s.done) return false;
    Sim& s = g_s;
    fase1::Settle();
    s.group = true;
    s.charge = true;
    s.bank = 1.0f;
    s.dump = 0.0f;
    s.split[0] = 3;
    s.split[1] = 0;
    s.split[2] = 2;
    s.tap = BestTap();
    for (int i = 0; i < 4; ++i) s.sector[i] = kIdeal[i];
    s.transfer = true;
    s.armed = true;
    s.excite = true;
    s.collapse = false;
    s.lever = kNotches;
    s.notch = kNotches;
    s.zeta = kZetaUp;
    s.surge = 0.0f;
    s.B = kNominalTesla;
    s.dB = 0.0f;
    StopMusic();
    if (g_hum == kInvalidVoice) g_hum = sfxfile::Loop("maquina_zumbido_loop", -36.0f);
    if (g_hum != kInvalidVoice) AudioService::SetVoiceVolumeDb(g_hum, -34.0f + 5.0f * static_cast<float>(kNotches), 1.2f);
    RegisterBox("Mesa_Encendido");
    Finish();
    Log::Info(L"[f2] fase 2 saltada");
    return true;
}

bool SkipStep() {
    if (!g_ready || !fase1::Done() || g_s.seq || g_s.done) return false;
    Sim& s = g_s;
    const Check* failing = nullptr;
    for (const Check& c : g_checks) {
        if (!c.ok) {
            failing = &c;
            break;
        }
    }
    if (!failing) return SetExcite(1);
    const std::string label = failing->label;
    const auto is = [&label](const char* head) { return label.rfind(head, 0) == 0; };
    if (is("SUPPLY")) {
        for (int i = 0; i < 3; ++i) fase1::CloseLine(i);
    } else if (is("BANK")) {
        s.group = true;
        s.charge = true;
        s.bank = 1.0f;
    } else if (is("BUS")) {
        s.tap = BestTap();
    } else if (is("TRANSFER")) {
        s.bank = std::max(s.bank, 1.0f);
        s.transfer = true;
    } else if (is("POWER SPLIT")) {
        s.split[0] = 3;
        s.split[1] = 0;
        s.split[2] = 2;
    } else if (is("SECTORS")) {
        for (int i = 0; i < 4; ++i) s.sector[i] = kIdeal[i];
    } else if (is("PROTECTION")) {
        s.armed = true;
    } else if (is("EMERGENCY")) {
        fase1::FixEmergency();
    } else if (is("COOLING")) {
        fase1::SetPumpFlow(2, 3);
        fase1::SetPumpFlow(3, 3);
        if (s.split[2] < 2) s.split[2] = 2;
        fase1::Hurry(40.0f, 8.0f);
    }
    sfxfile::Play("luz_tablero", -6.0f);
    Say("Skipped: " + label, true);
    return true;
}

bool Done() { return g_s.done; }

void Release() {
    g_s.released = true;
    g_s.charge = false;
    g_s.bank = 0.0f;
    g_s.dump = 0.0f;
}

int Split(int index) { return index >= 0 && index < 3 ? g_s.split[index] : 0; }

int Sector(int index) { return index >= 0 && index < 4 ? g_s.sector[index] : 0; }

void SetSectorField(int index, int value) {
    if (index >= 0 && index < 4) g_s.sector[index] = std::clamp(value, 0, 4);
}

float BusVoltage() { return Voltage(); }

float Bank() { return g_s.bank; }

bool Charging() { return g_s.charge; }

bool TransferClosed() { return g_s.transfer; }

int Rearms() { return g_s.rearms; }

int Kicks() { return g_s.kicks; }

void SetBeamHeat(float kelvin) { g_s.beamHeat = std::max(0.0f, kelvin); }

void SetDrive(float factor) { g_s.drive = std::max(0.0f, factor); }

void ForceBeamPower() {
    g_s.split[0] = 1;
    g_s.split[1] = 2;
    g_s.split[2] = 3;
    g_s.tap = 4;
    g_s.transfer = false;
    g_s.group = true;
    g_s.charge = true;
    g_s.bank = 1.0f;
    ++g_s.kicks;
}

float FieldTesla()
{
    return g_s.B;
}

void RampDown()
{
    g_s.frozen = false;
    g_s.excite = false;
    g_s.lever = 0;
    g_s.stable = 0;
    g_s.settle = 0.0f;
    g_s.zeta = kZetaDown;
}

bool Active() { return g_ready; }

const std::string& GuidePlace() { return g_place; }

}

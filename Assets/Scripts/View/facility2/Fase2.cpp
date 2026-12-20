#include "Fase2.h"
#include "Fase1.h"
#include "FocusNav.h"
#include "Glow.h"
#include "Chip.h"
#include "Pantallas.h"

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
constexpr float kDuckAt = 82.0f;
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

struct Cut {
    float t;
    const char* view;
    dx::XMFLOAT3 drift;
};

constexpr Cut kCuts[] = {
    {0.0f, "Mesa_Encendido", {0.0f, 0.0f, 0.035f}},
    {4.0f, "Potencia_Pantalla", {0.0f, 0.0f, 0.04f}},
    {8.0f, "Cine_Tunel", {0.0f, 0.0f, 0.9f}},
    {11.6f, "Cine_HeliceIzq", {0.25f, 0.0f, 0.5f}},
    {15.2f, "Cine_InyIzq", {0.0f, 0.15f, 0.6f}},
    {18.4f, "Cine_Disco", {0.0f, 0.0f, 0.4f}},
    {22.0f, "Cine_Cenital", {0.3f, 0.0f, 0.5f}},
    {25.2f, "Pantalla_Imanes", {0.0f, 0.0f, 0.03f}},
    {28.0f, "Cine_BarrilDer", {0.0f, 0.0f, 0.5f}},
    {31.6f, "Cine_HeliceDer", {-0.25f, 0.0f, 0.5f}},
    {35.4f, "Cine_InyDer", {0.0f, 0.15f, 0.6f}},
    {39.0f, "Cine_Axial", {-0.3f, 0.0f, 0.5f}},
    {43.0f, "Cine_Tunel2", {0.0f, 0.0f, 0.9f}},
    {47.0f, "Cine_Flanco", {0.0f, 0.0f, 0.6f}},
    {51.5f, "Cine_EngraneIzq", {0.3f, 0.0f, 0.7f}},
    {55.5f, "Pantalla_Imanes", {0.0f, 0.0f, 0.03f}},
    {58.5f, "Cine_CoronaDer", {0.0f, 0.0f, 0.8f}},
    {63.0f, "Cine_Disco2", {0.0f, 0.0f, 0.5f}},
    {66.4f, "Cine_Final", {0.0f, 0.0f, -1.1f}},
    {72.0f, "Cine_Tunel", {0.0f, 0.0f, -0.9f}},
    {76.0f, "Monitor3", {0.0f, 0.0f, 0.03f}},
    {80.0f, "Mesa_Encendido", {0.0f, 0.0f, 0.035f}},
};
constexpr size_t kCutCount = sizeof(kCuts) / sizeof(kCuts[0]);

struct Shot {
    const char* name;
    dx::XMFLOAT3 eye;
    dx::XMFLOAT3 target;
};

const Shot kShots[] = {
    {"Cine_Tunel", {0.0f, 0.5f, 6.0f}, {0.0f, 0.0f, 44.0f}},
    {"Cine_BarrilIzq", {-9.0f, 4.0f, 15.0f}, {-34.0f, 7.0f, 33.0f}},
    {"Cine_BarrilDer", {9.0f, 4.0f, 15.0f}, {34.0f, 7.0f, 33.0f}},
    {"Cine_Disco", {-6.0f, -2.0f, 22.0f}, {14.0f, 3.0f, 28.0f}},
    {"Cine_Disco2", {6.0f, -2.0f, 22.0f}, {-14.0f, 3.0f, 28.0f}},
    {"Cine_Tunel2", {-8.0f, -2.0f, 8.0f}, {4.0f, 0.0f, 46.0f}},
    {"Cine_Flanco", {15.0f, -8.0f, 14.0f}, {-2.0f, 0.0f, 27.0f}},
    {"Cine_Final", {8.0f, -3.0f, 30.0f}, {-12.0f, 2.0f, 26.0f}},
    {"Cine_HeliceIzq", {-12.0f, -1.0f, 12.0f}, {-24.0f, -4.5f, 26.0f}},
    {"Cine_HeliceDer", {12.0f, -1.0f, 12.0f}, {24.0f, -4.5f, 26.0f}},
    {"Cine_InyIzq", {-10.0f, 2.0f, 26.0f}, {-35.0f, 6.0f, 26.0f}},
    {"Cine_InyDer", {10.0f, 2.0f, 26.0f}, {35.0f, 6.0f, 26.0f}},
    {"Cine_Cenital", {3.0f, -3.0f, 24.0f}, {0.0f, 27.0f, 26.0f}},
    {"Cine_Axial", {3.0f, 3.0f, 24.0f}, {0.0f, -27.0f, 26.0f}},
    {"Cine_EngraneIzq", {-12.0f, -3.0f, 16.0f}, {-41.0f, -4.5f, 26.0f}},
    {"Cine_CoronaDer", {4.0f, -6.0f, 12.0f}, {40.0f, -4.5f, 26.0f}},
};
const char* const kShotBoxes[] = {"Mesa_Encendido", "Potencia_Pantalla", "Pantalla_Imanes", "Monitor3"};
constexpr float kRiserLead = 2.6f;
constexpr float kLightStart = 3.0f;
constexpr float kLightEnd = 78.0f;
constexpr float kNotchFloor = 0.12f;
constexpr float kShaftSpeed = 110.0f;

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
    int notch = 0;
    bool ducked = false;
    float endWait = 0.0f;
    float flash = 0.0f;
    bool flashOwned = false;
    bool flashRed = false;
    float surge = 0.0f;
    float rumble = 0.0f;
    bool riser[kNotches]{};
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
    return fase1::LoadUnits() + (g_s.group ? 2.0f : 0.0f) + (g_s.group && g_s.charge ? 2.0f : 0.0f);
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

void Flash(float amount, bool red) {
    if (Settings::ReduceFlashing()) return;
    g_s.flash = amount;
    g_s.flashOwned = true;
    g_s.flashRed = red;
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
    Flash(0.5f, true);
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
        Views::SetCinematic(false);
        Views::GoTo("Mesa_Encendido");
    }
    StopMusic();
    sfxfile::Play("crujido_termico_a", -2.0f);
    After(0.35f, [] { sfxfile::Play("crujido_termico_c", -4.0f); });
    Beep(true);
    After(0.8f, [] { Beep(true); });
    Views::Shake(0.02f, 0.7f);
    Flash(0.6f, true);
    Say(std::string("QUENCH: ") + why + ". Redo the sequence", false);
    Log::Info(L"[f2] quench: " + Utf8ToWide(why));
}

bool Gate() {
    if (!fase1::Done()) {
        Beep(false);
        Say("Phase 1 must be complete first", false);
        return false;
    }
    if (g_s.seq || g_s.done) {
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
    sfxfile::Play(on ? "valvula_abre" : "valvula_cierra", -4.0f);
    if (on) Say("Capacitor bank charging", true);
    return true;
}

bool SetTap(int v) {
    if (!Gate()) return false;
    g_s.tap = std::clamp(v, 0, 4);
    sfxfile::Play("boton_pulsa", -8.0f);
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
    sfxfile::Play("boton_pulsa", -8.0f);
    if (g_s.sector[i] == kIdeal[i] && PowerOn()) sfxfile::Play("luz_tablero", -12.0f);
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
    for (const char* box : kShotBoxes) RegisterBox(box);
    for (const Shot& shot : kShots) Views::Register(shot.name, shot.eye, shot.target, std::string());
    Views::SetCinematic(true);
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
    if (want && g_loop == kInvalidVoice) g_loop = sfxfile::Loop("bomba_turbo_loop", -28.0f);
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

    fase1::SetMagnetHeat(MagnetHeat());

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
    if ((s.seq || s.done) && !s.collapse) {
        const float temp = fase1::Temperature();
        if (temp > kQuenchTemp) {
            Trip(fase1::CryoHolding() ? "magnets too warm" : "cooling lost");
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
        Views::Shake(0.035f, 1.6f);
        Flash(1.0f, false);
    }
    Log::Info(L"[f2] muesca " + std::to_wstring(k));
}

void Finish() {
    Sim& s = g_s;
    s.seq = false;
    s.done = true;
    s.frozen = true;
    s.stable = kNotches;
    Views::SetCinematic(false);
    Views::GoTo("Mesa_Encendido");
    g_hintLeft = 6.0f;
    Say("Phase 2 complete: the field is stable", true);
    Log::Info(L"[f2] fase 2 completa");
}

void PlaceLamps(const char* view);

void UpdateSequence(float dt) {
    Sim& s = g_s;
    if (!s.seq) return;
    s.seqClock += dt;
    const double t = SequenceTime();
    while (s.cut < kCutCount && t >= kCuts[s.cut].t) {
        const Cut& cut = kCuts[s.cut];
        Views::GoTo(cut.view);
        PlaceLamps(cut.view);
        const float next = s.cut + 1 < kCutCount ? kCuts[s.cut + 1].t : kSequenceEnd;
        const float span = std::max(0.5f, next - cut.t);
        Views::Dolly({cut.drift.x * span, cut.drift.y * span, cut.drift.z * span}, span, true);
        ++s.cut;
    }
    for (int n = 0; n < kNotches; ++n) {
        if (s.riser[n] || t < kNotchAt[n] - kRiserLead) continue;
        s.riser[n] = true;
        Sfx::Play("laser_rise", -9.0f + static_cast<float>(n));
    }
    s.rumble -= dt;
    if (s.rumble <= 0.0f) {
        s.rumble = 0.5f;
        if (s.surge < 0.2f) Views::Shake(0.0015f * static_cast<float>(1 + s.notch), 0.6f);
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

void PlaceLamps(const char* view) {
    const Shot* shot = nullptr;
    for (const Shot& candidate : kShots) {
        if (std::strcmp(candidate.name, view) == 0) {
            shot = &candidate;
            break;
        }
    }
    int front = 0;
    int core = 0;
    for (const Rig& rig : g_rigs) {
        dx::XMFLOAT3 p = rig.pos;
        if (shot) {
            const dx::XMFLOAT3& e = shot->eye;
            const dx::XMFLOAT3& t = shot->target;
            const bool isCore = rig.node->name.rfind("Acel_Nucleo", 0) == 0;
            const int n = isCore ? core++ : front++;
            const float k = isCore ? (n == 0 ? 1.0f : 0.5f) : (n == 0 ? 0.25f : 0.6f);
            const float lift = isCore ? (n == 0 ? 0.0f : -3.0f) : (n == 0 ? 3.0f : 6.0f);
            p = {e.x + (t.x - e.x) * k, e.y + (t.y - e.y) * k + lift, e.z + (t.z - e.z) * k};
        }
        rig.node->transform.position[0] = p.x;
        rig.node->transform.position[1] = p.y;
        rig.node->transform.position[2] = p.z;
    }
}

void UpdateLights(float dt) {
    Sim& s = g_s;
    s.surge = std::max(0.0f, s.surge - dt / 1.3f);
    const bool lit = s.notch >= 1;
    float hex = 0.0f;
    if (s.seq) {
        const float t = static_cast<float>(SequenceTime());
        const float climb = std::clamp((t - kLightStart) / (kLightEnd - kLightStart), 0.0f, 1.0f);
        const float reach = std::max(climb, kNotchFloor * static_cast<float>(s.notch));
        hex = reach;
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
    for (const Rig& rig : g_rigs) {
        rig.node->active = lit;
        if (rig.node->light) {
            rig.node->light->intensity = rig.intensity;
            rig.node->light->color = rig.color;
        }
    }
    if (s.flashOwned) {
        s.flash -= dt / 0.6f;
        if (s.flash <= 0.0f) {
            s.flash = 0.0f;
            s.flashOwned = false;
            ScreenFlash::Set({0.0f, 0.0f, 0.0f}, 0.0f);
        } else {
            ScreenFlash::Set(s.flashRed ? dx::XMFLOAT3{1.0f, 0.2f, 0.12f} : dx::XMFLOAT3{0.7f, 0.9f, 1.0f}, s.flash);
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
    }
    for (const auto& child : node.children) {
        if (child) CollectSpins(*child);
    }
}

void UpdateMachine(float dt) {
    const Sim& s = g_s;
    const float field = std::pow(std::clamp(s.B / kNominalTesla, 0.0f, 1.0f), 0.6f);
    const float ease = 1.0f - std::exp(-1.6f * dt);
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

void PaintStatus(UiDrawList& ui, int width, int height) {
    const Sim& s = g_s;
    const UiColor head{0.45f, 0.85f, 1.0f, 1.0f};
    const UiColor ok{0.45f, 1.0f, 0.55f, 1.0f};
    const UiColor bad{1.0f, 0.4f, 0.32f, 1.0f};
    const UiColor dim{0.62f, 0.7f, 0.78f, 1.0f};
    const UiColor gold{1.0f, 0.80f, 0.30f, 1.0f};
    char buf[64];
    const float temp = fase1::Temperature();
    ui.AddText(4.0f, 2.0f, "SUPERCONDUCTING MAGNETS", head, 1);
    std::snprintf(buf, sizeof(buf), "%.2f T", s.B);
    ui.AddText(4.0f, 11.0f, buf, s.frozen ? ok : gold, 2);
    ui.AddText(104.0f, 11.0f, "CURRENT", dim, 1);
    std::snprintf(buf, sizeof(buf), "%.2f kA", s.B / kTeslaPerKa);
    ui.AddText(104.0f, 21.0f, buf, dim, 1);
    std::snprintf(buf, sizeof(buf), "TEMP %.2f K   LIMIT %.1f K", temp, kQuenchTemp);
    ui.AddText(4.0f, 29.0f, buf, temp > kQuenchTemp - 0.03f ? bad : (temp > kWarnTemp ? gold : ok), 1);
    const float pulse = 0.5f + 0.5f * std::sin(g_clock * 6.0f);
    const float pipY = height >= 70 ? 44.0f : 39.0f;
    for (int k = 0; k < kNotches; ++k) {
        const float x = 4.0f + 35.0f * static_cast<float>(k);
        const bool lit = s.stable > k || s.frozen;
        const bool now = !lit && s.lever == k + 1;
        ui.AddRectOutline(UiRect{x, pipY, 32.0f, 9.0f}, UiColor{0.35f, 0.5f, 0.62f, 1.0f}, 1.0f);
        if (lit) ui.AddRect(UiRect{x + 1.0f, pipY + 1.0f, 30.0f, 7.0f}, ok);
        if (now) ui.AddRect(UiRect{x + 1.0f, pipY + 1.0f, 30.0f, 7.0f}, UiColor{1.0f, 0.8f, 0.3f, 0.35f + 0.5f * pulse});
    }
    if (height >= 70) {
        int closed = 0;
        for (const Check& c : g_checks) closed += c.ok ? 1 : 0;
        ui.AddText(4.0f, 60.0f, "L1", s.excite ? ok : dim, 1);
        ui.AddText(22.0f, 60.0f, "L2", s.stable == kNotches ? ok : dim, 1);
        ui.AddText(40.0f, 60.0f, "L3", s.frozen ? ok : dim, 1);
        std::snprintf(buf, sizeof(buf), "INTERLOCKS %d/%d", closed, static_cast<int>(g_checks.size()));
        ui.AddText(86.0f, 60.0f, buf, closed == static_cast<int>(g_checks.size()) ? ok : dim, 1);
    }
    (void)width;
}

void DrawScreens() {
    if (!fase1::Done() || !PowerOn()) return;
    if (UiDrawList* ui = pantallas::Claim("Pantalla_Imanes")) PaintStatus(*ui, 180, 80);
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
    if (GameObject* machine = FindByPath(SceneService::MutableRoots(), "Maquina")) CollectSpins(*machine);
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
    UpdateSequence(dt);
    g_checks = BuildChecks();
    UpdateLights(dt);
    UpdateMachine(dt);
    for (auto& animate : g_animators) animate(dt);
    DrawScreens();
    UpdateGuide();
    DrawGuide(dt);
}

void Shutdown() {
    if (g_s.seq) Views::SetCinematic(false);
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
    g_later.clear();
    g_checks.clear();
    g_place.clear();
    if (g_ready) fase1::SetMagnetHeat(0.0f);
    g_ready = false;
}

void DrawMonitor(UiDrawList& ui) { PaintStatus(ui, 180, 50); }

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
        int best = 2;
        float bestError = 1e9f;
        for (int tap = 0; tap <= 4; ++tap) {
            const float error = std::fabs(kTapStep * static_cast<float>(tap - 2) - kLoadSag * LoadTotal());
            if (error < bestError) {
                bestError = error;
                best = tap;
            }
        }
        s.tap = best;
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

bool Active() { return g_ready; }

const std::string& GuidePlace() { return g_place; }

}
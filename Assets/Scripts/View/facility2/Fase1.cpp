#include "Fase1.h"
#include "FocusNav.h"
#include "Mapa2.h"
#include "Fase2.h"
#include "Chip.h"
#include "Pantallas.h"
#include "Fase3.h"
#include "Fase4.h"
#include "finales/Finales.h"
#include "../../Services/GameFlow.h"
#include "../../Services/GameWorld.h"
#include "../../Services/HudOverlays.h"
#include "../../Services/MeshPoints.h"
#include "../../Services/SafeArea.h"
#include "../../Services/SfxFile.h"
#include "../../Services/SplitView.h"
#include "../../Services/TransformMath.h"
#include "../../Services/Views.h"
#include "../../Services/ViewTravel.h"
#include "../../Services/GhostFrame.h"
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
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;
namespace dx = DirectX;

namespace {

constexpr const char* kTag = "MandoFase1";

constexpr float kVacuumTotal = 80.0f;
constexpr float kRotaryEnd = 25.0f;
constexpr float kTurboEnd = 55.0f;
constexpr float kBeepEvery = 20.0f;
constexpr float kGradientLimit = 75.0f;
constexpr float kOverSeconds = 1.5f;
constexpr float kLockSeconds = 10.0f;
constexpr float kStableSeconds = 10.0f;
constexpr float kCoolSeconds = 9.0f;
constexpr float kDoorTravel = 1.45f;

struct Sim {
    bool blade[3]{};
    bool gate = true;
    bool cut = true;
    bool cryo[2]{true, true};
    bool vacuumSwitch = false;
    bool pump[4]{};
    bool tripped[4]{};
    int flow[4]{};
    bool valve[3]{};
    int helio = 0;

    float vacuum = 0.0f;
    float temp = 300.0f;
    float gradient = 0.0f;
    float over = 0.0f;
    float lock = 0.0f;
    int strikes = 0;
    float heat[4]{};
    float tank[3]{1.0f, 1.0f, 1.0f};
    float stable = 0.0f;
    float beepClock = 0.0f;
    float crackClock = 12.0f;

    bool cooling = false;
    bool lamp1 = false;
    bool lamp2 = false;
    bool lamp3 = false;
    bool done = false;
};

struct Later {
    float at;
    std::function<void()> run;
};

struct Loops {
    VoiceId grid = kInvalidVoice;
    VoiceId rotary = kInvalidVoice;
    VoiceId turbo = kInvalidVoice;
    VoiceId helium = kInvalidVoice;
    VoiceId compressor = kInvalidVoice;
    VoiceId machine = kInvalidVoice;
    VoiceId rotaryStart = kInvalidVoice;
    VoiceId turboStart = kInvalidVoice;
    bool rotaryOn = false;
    bool turboOn = false;
    float rotaryAge = 0.0f;
    float turboAge = 0.0f;
};

struct Task {
    const char* box;
    std::string node;
    float radius;
    std::function<bool()> done;
};

struct Step {
    std::string title;
    std::string text;
    std::vector<Task> tasks;
    std::function<bool()> wait;
    std::string brief;
    bool hasLook = false;
    Task look{"", "", 0.0f, nullptr};
};

struct Toast {
    std::string text;
    bool good = true;
    float left = 0.0f;
};

struct Monitor {
    ScreenId id = kNoScreen;
    GameObject* node = nullptr;
    int submesh = -1;
    bool shown = false;
};

Sim g_sim;
Loops g_loops;
std::vector<Later> g_later;
std::vector<std::unique_ptr<Interactable>> g_controls;
std::vector<std::pair<GameObject*, bool>> g_tagged;
std::vector<std::function<void(float)>> g_animators;
std::set<std::string> g_bound;
std::vector<Step> g_steps;
Toast g_toast;
std::set<std::string> g_seen;
std::string g_place;
std::string g_objTitle;
std::string g_objText;
const Task* g_curTask = nullptr;
int g_curIndex = 0;
int g_hintStep = -1;
float g_hintLeft = 0.0f;
Monitor g_monitors[5];

struct SceneRun {
    int phase = 0;
    int kind = 0;
    int level = 0;
    std::string target;
    std::string origin;
    float time = 0.0f;
    float still = 0.0f;
    float linger = -1.0f;
};

constexpr float kScale = 8.0f;

SceneRun g_scene;
float g_scale = 1.0f;
float g_skip = 1.0f;
int g_skipStep = -1;
float g_skipTime = 0.0f;
float g_wantVacuum = 0.0f;
float g_tempWatch = 0.0f;
float g_magnetHeat = 0.0f;
GameObject* g_lamp = nullptr;
GameObject* g_portal = nullptr;
float g_clock = 0.0f;
bool g_active = false;
bool g_ready = false;
std::mt19937 g_rng{20261217u};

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
    g_toast.left = 3.5f;
}

void StopLoop(VoiceId& voice, float fade = 0.35f) {
    sfxfile::Stop(voice, fade);
    voice = kInvalidVoice;
}

bool GridUp() { return g_sim.blade[2]; }

bool Running(int pump) {
    return g_sim.pump[pump] && g_sim.blade[1] && g_sim.blade[2] && g_sim.cut && !g_sim.tripped[pump];
}

int BladesClosed() { return int(g_sim.blade[0]) + int(g_sim.blade[1]) + int(g_sim.blade[2]); }

bool Holding() {
    const Sim& s = g_sim;
    return s.blade[1] && s.blade[2] && s.cut && s.cryo[0] && s.cryo[1] && s.valve[2] && s.helio == 3 && Running(2) && Running(3) &&
           s.flow[2] >= 2 && s.flow[3] >= 2 && s.vacuum >= kVacuumTotal - 0.5f;
}

void Beep(bool fast) { sfxfile::Play(fast ? "beep_warn_rapido" : "beep_warn", -14.0f); }

void SetBlade(int i, bool closed) {
    if (g_sim.blade[i] == closed) return;
    g_sim.blade[i] = closed;
    sfxfile::Play(closed ? "cuchilla_cierra" : "cuchilla_abre", -4.0f);
    if (i == 2) {
        Say(closed ? "Grid restored" : "Grid down: everything is off", closed);
    } else {
        Say(std::string("Power line ") + std::to_string(i + 1) + (closed ? " connected" : " disconnected"), closed);
    }
    Log::Info(L"[f1] cuchilla " + std::to_wstring(i + 1) + (closed ? L" cerrada" : L" abierta"));
}

void SetGate(bool open) {
    if (g_sim.gate == open) return;
    g_sim.gate = open;
    sfxfile::Play(open ? "compuerta_abre" : "compuerta_cierra", open ? -4.0f : -2.0f);
    sfxfile::Play("corredera", -8.0f);
    Say(open ? "Gate open: the vacuum cannot drop" : "Gate closed", !open);
    Log::Info(open ? L"[f1] compuerta abierta" : L"[f1] compuerta cerrada");
}

void SetCut(bool closed) {
    if (g_sim.cut == closed) return;
    g_sim.cut = closed;
    sfxfile::Play(closed ? "cuchilla_cierra" : "cuchilla_abre", -4.0f);
    if (!closed) Beep(false);
    Say(closed ? "Emergency cutoff closed" : "Emergency cutoff open: no power", closed);
    Log::Info(closed ? L"[f1] corte de emergencia cerrado" : L"[f1] corte de emergencia abierto");
}

void SetCryoValve(int i, bool open) {
    if (g_sim.cryo[i] == open) return;
    g_sim.cryo[i] = open;
    sfxfile::Play(open ? "valvula_abre" : "valvula_cierra", -4.0f);
    if (!open) Beep(false);
    Say(open ? "Cryo valve open" : "Cryo valve closed: no helium", open);
    Log::Info(L"[f1] criogenico " + std::to_wstring(i + 1) + (open ? L" abierto" : L" cerrado"));
}

void StopTurbo(float fade) {
    StopLoop(g_loops.turboStart, fade);
    StopLoop(g_loops.turbo, fade);
    g_loops.turboOn = false;
    g_loops.turboAge = 0.0f;
}

void UpdateVacuumSounds(float dt, bool powered) {
    Loops& l = g_loops;
    if (powered && !l.rotaryOn) {
        l.rotaryOn = true;
        l.rotaryAge = 0.0f;
        l.rotaryStart = sfxfile::Start("bomba_rotativa_arranca", -8.0f);
    } else if (!powered && l.rotaryOn) {
        l.rotaryOn = false;
        StopLoop(l.rotaryStart, 0.2f);
        StopLoop(l.rotary, 0.2f);
        StopTurbo(2.5f);
        sfxfile::Play("bomba_rotativa_para", -8.0f);
    }
    if (!powered) return;
    l.rotaryAge += dt;
    if (l.rotary == kInvalidVoice && l.rotaryAge >= 3.3f) l.rotary = sfxfile::Loop("bomba_rotativa_loop", -14.0f, 1.6f);

    const bool turbo = !g_sim.gate && g_sim.vacuum >= kRotaryEnd;
    if (turbo && !l.turboOn) {
        l.turboOn = true;
        if (l.turboAge < 1.0f) l.turboStart = sfxfile::Start("bomba_turbo_arranca", -18.0f);
        Say("Turbo pump running", true);
    } else if (!turbo && l.turboOn) {
        StopTurbo(2.5f);
    }
    if (!l.turboOn) return;
    l.turboAge += dt;
    if (l.turbo == kInvalidVoice && l.turboAge >= 8.6f) l.turbo = sfxfile::Loop("bomba_turbo_loop", -18.0f, 1.2f);
}

void SetVacuumSwitch(bool on) {
    if (g_sim.vacuumSwitch == on) return;
    g_sim.vacuumSwitch = on;
    sfxfile::Play(on ? "interruptor_on" : "interruptor_off", -4.0f);
    Log::Info(on ? L"[f1] vacio encendido" : L"[f1] vacio apagado");
    if (on && !g_sim.blade[0]) Say("No power: connect line 1 first", false);
    if (on && g_sim.blade[0]) {
        g_wantVacuum = 1.5f;
        Say("Vacuum pumps running", true);
    }
}

void SetPump(int i, bool on) {
    if (g_sim.pump[i] == on) return;
    const bool ran = Running(i);
    g_sim.pump[i] = on;
    if (!on && ran) sfxfile::Play("bomba_rotativa_para", -14.0f);
    sfxfile::Play(on ? "interruptor_on" : "interruptor_off", -4.0f);
    if (on && g_sim.blade[1]) sfxfile::Play("bomba_rotativa_arranca", -10.0f);
    if (on && !g_sim.blade[1]) Say("Pump has no power: connect line 2", false);
    Log::Info(L"[f1] bomba " + std::to_wstring(i + 1) + (on ? L" marcha" : L" paro"));
}

void SetFlow(int i, int level, bool dial = false) {
    level = std::clamp(level, 0, 4);
    if (g_sim.flow[i] == level) return;
    if (dial && fase4::Preparing()) {
        Beep(false);
        Say("Pumps in local: set them in the cooling room", false);
        return;
    }
    sfxfile::Play(dial ? "perilla" : level > g_sim.flow[i] ? "palanca_sube" : "palanca_baja", -6.0f);
    g_sim.flow[i] = level;
    if (level == 4) Say("Max flow: the pump overheats", false);
}

void SetValve(int i, bool open) {
    if (g_sim.valve[i] == open) return;
    if (open && g_sim.tank[i] <= 0.02f) {
        Beep(true);
        Say("Tank empty: wait for it to refill", false);
        return;
    }
    g_sim.valve[i] = open;
    sfxfile::Play(open ? "valvula_abre" : "valvula_cierra", -4.0f);
    Log::Info(L"[f1] valvula " + std::to_wstring(i + 1) + (open ? L" abierta" : L" cerrada"));
}

bool SetHelio(int level) {
    level = std::clamp(level, 0, 3);
    if (level == g_sim.helio) return true;
    if (g_sim.lock > 0.0f && level > g_sim.helio) {
        Beep(true);
        Say("Helium locked: wait for the gradient to settle", false);
        return false;
    }
    sfxfile::Play("volante_giro", -6.0f);
    g_sim.helio = level;
    if (level > 0) g_tempWatch = 2.5f;
    Log::Info(L"[f1] helio en la muesca " + std::to_wstring(level));
    return true;
}

float HelioTarget(int d) { return d == 1 ? 80.0f : (d == 2 ? 4.5f : (d == 3 ? 1.9f : 300.0f)); }

float HelioSpan(int d) { return d == 1 ? 220.0f : (d == 2 ? 75.5f : (d == 3 ? 2.6f : 1.0f)); }

float Clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

float MeanFlow(int a, int b) { return (g_sim.flow[a] + g_sim.flow[b]) * 0.125f; }

float PressureOf(float v) {
    float logp = 0.0f;
    if (v <= kRotaryEnd) {
        logp = 3.0f - 4.0f * (v / kRotaryEnd);
    } else if (v <= kTurboEnd) {
        logp = -1.0f - 5.0f * ((v - kRotaryEnd) / (kTurboEnd - kRotaryEnd));
    } else {
        logp = -6.0f - 3.0f * ((v - kTurboEnd) / (kVacuumTotal - kTurboEnd));
    }
    return std::pow(10.0f, logp);
}

void UpdateVacuum(float dt) {
    Sim& s = g_sim;
    const bool powered = s.blade[0] && s.blade[2] && s.cut && s.vacuumSwitch;
    UpdateVacuumSounds(dt, powered);
    if (!powered) {
        if (s.vacuum > 0.0f) s.vacuum = std::max(0.0f, s.vacuum - 3.0f * dt);
        if (s.vacuum < kVacuumTotal - 0.5f && s.lamp1) {
            s.lamp1 = false;
            s.lamp2 = false;
            s.lamp3 = false;
        }
        s.beepClock = 0.0f;
        return;
    }
    const float before = s.vacuum;
    const float cap = s.gate ? kRotaryEnd : kVacuumTotal;
    s.vacuum = std::min(cap, s.vacuum + dt);

    if (s.gate && s.vacuum >= kRotaryEnd - 0.01f) {
        s.beepClock += dt;
        if (s.beepClock >= kBeepEvery || before < kRotaryEnd - 0.01f) {
            s.beepClock = 0.0f;
            Beep(false);
            Say("Vacuum stuck: there is a leak, close the gate", false);
            Log::Info(L"[f1] el vacio no baja de 0,1 mbar: compuerta abierta");
        }
    } else {
        s.beepClock = 0.0f;
    }
    if (!s.lamp1 && s.vacuum >= kVacuumTotal - 0.01f) {
        s.lamp1 = true;
        sfxfile::Play("vacio_ok", -4.0f);
        Say("Vacuum complete", true);
        Log::Info(L"[f1] luz 1: vacio listo");
    }
}

void UpdatePumps(float dt) {
    Sim& s = g_sim;
    for (int i = 0; i < 4; ++i) {
        const bool hot = Running(i) && s.flow[i] == 4;
        s.heat[i] = std::clamp(s.heat[i] + (hot ? 0.05f : -0.08f) * dt, 0.0f, 1.2f);
        if (s.heat[i] >= 1.0f && !s.tripped[i]) {
            s.tripped[i] = true;
            Beep(true);
            sfxfile::Play("crujido_termico_c", -6.0f);
            Say("A pump overheated and stopped: lower the flow", false);
            Log::Info(L"[f1] bomba " + std::to_wstring(i + 1) + L" se recalento y se paro");
        }
        if (s.tripped[i] && s.heat[i] < 0.3f) {
            s.tripped[i] = false;
            Say("Pump rearmed", true);
            Log::Info(L"[f1] bomba " + std::to_wstring(i + 1) + L" rearmada");
        }
    }
}

void UpdateCryo(float dt) {
    Sim& s = g_sim;
    if (s.done) {
        s.cooling = false;
        const bool holding = Holding();
        const float goal = holding ? 1.9f + g_magnetHeat : 300.0f;
        const float rate = holding ? 0.12f : 0.0002f;
        s.temp += (goal - s.temp) * (1.0f - std::exp(-dt * rate));
        return;
    }
    const int d = s.helio;
    bool ok = false;
    float f = 0.0f;
    if (s.blade[1] && s.blade[2] && s.cut && s.cryo[0] && s.cryo[1] && s.lamp1 && d > 0) {
        if (d == 1) {
            ok = s.valve[0] && (Running(0) || Running(1));
            f = (Running(0) ? s.flow[0] : 0) + (Running(1) ? s.flow[1] : 0);
            f = f / ((Running(0) ? 1 : 0) + (Running(1) ? 1 : 0) + 1e-6f) * 0.25f;
        } else if (d == 2) {
            ok = s.temp <= 88.0f && s.valve[1] && Running(0) && Running(1);
            f = MeanFlow(0, 1);
        } else {
            ok = s.temp <= 4.7f && s.valve[2] && Running(2) && Running(3);
            f = MeanFlow(2, 3);
        }
    }

    s.cooling = ok && f > 0.0f;
    const float target = HelioTarget(d);
    if (ok && f > 0.0f) {
        s.temp += (target - s.temp) * (1.0f - std::exp(-dt * f / kCoolSeconds));
        const float frac = Clamp01((s.temp - target) / HelioSpan(d));
        const float want = 95.0f * std::pow(f, 1.2f) * frac;
        s.gradient += (want - s.gradient) * (1.0f - std::exp(-dt * 4.0f));
        const int tank = d - 1;
        s.tank[tank] = std::max(0.0f, s.tank[tank] - 0.006f * f * dt);
        if (s.tank[tank] <= 0.0f && s.valve[tank]) {
            s.valve[tank] = false;
            Beep(true);
            sfxfile::Play("valvula_cierra", -4.0f);
            Say("Tank empty: the valve closed itself", false);
            Log::Info(L"[f1] tanque " + std::to_wstring(tank + 1) + L" vacio: la valvula se cierra");
        }
    } else {
        s.temp += (300.0f - s.temp) * 0.0015f * dt;
        s.gradient = std::max(0.0f, s.gradient - 30.0f * dt);
    }
    for (int t = 0; t < 3; ++t) {
        if (!(ok && f > 0.0f && d - 1 == t) && !s.valve[t]) s.tank[t] = std::min(1.0f, s.tank[t] + 0.01f * dt);
    }

    if (s.gradient > kGradientLimit) {
        s.over += dt;
    } else {
        s.over = std::max(0.0f, s.over - dt);
    }
    if (s.over >= kOverSeconds) {
        s.over = 0.0f;
        s.strikes += 1;
        s.lock = kLockSeconds;
        s.gradient = 0.0f;
        Beep(true);
        sfxfile::Play("crujido_termico_a", -2.0f);
        const int back = std::max(0, d - 1);
        s.helio = s.strikes >= 3 ? 0 : back;
        s.temp = std::min(300.0f, s.temp + HelioSpan(d) * 0.2f);
        Say("Cooled too fast: the helium backs off", false);
        Log::Info(L"[f1] gradiente pasado de 75 K: golpe " + std::to_wstring(s.strikes));
    }
    s.lock = std::max(0.0f, s.lock - dt);

    if (!s.lamp2 && s.temp <= 1.95f && s.lamp1) {
        s.lamp2 = true;
        s.temp = 1.9f;
        sfxfile::Play("vacio_ok", -4.0f);
        Say("Final temperature reached: 1.9 K", true);
        Log::Info(L"[f1] luz 2: 1,9 K");
    }
    if (s.lamp2 && !s.lamp3) {
        if (s.temp <= 1.95f && Running(2) && Running(3) && s.flow[2] >= 2 && s.flow[3] >= 2 && s.helio == 3) {
            s.stable += dt;
        } else {
            s.stable = 0.0f;
        }
        if (s.stable >= kStableSeconds) {
            s.lamp3 = true;
            Log::Info(L"[f1] luz 3: estable");
        }
    }
    if (ok && f > 0.0f && s.temp < 250.0f) {
        s.crackClock -= dt;
        if (s.crackClock <= 0.0f) {
            s.crackClock = 12.0f + std::uniform_real_distribution<float>(0.0f, 14.0f)(g_rng);
            static const char* const kCracks[] = {"crujido_termico_a", "crujido_termico_b", "crujido_termico_c"};
            sfxfile::Play(kCracks[g_rng() % 3], -10.0f);
        }
    }
}

void UpdateFinale() {
    Sim& s = g_sim;
    if (!s.lamp3 || s.done) return;
    s.done = true;
    sfxfile::Play("fase_lista", -4.0f);
    Say("Phase 1 complete: the machine powers on", true);
    After(1.5f, [] { sfxfile::Play("maquina_enciende", -4.0f); });
    After(13.5f, [] { g_loops.machine = sfxfile::Loop("maquina_zumbido_loop", -18.0f, 1.6f); });
    Log::Info(L"[f1] fase 1 completa");
}

void UpdateLoops() {
    Sim& s = g_sim;
    const int blades = BladesClosed();
    if (blades > 0 && g_loops.grid == kInvalidVoice) g_loops.grid = sfxfile::Loop("red_zumbido_loop", -30.0f);
    if (blades == 0) StopLoop(g_loops.grid);
    if (g_loops.grid != kInvalidVoice) sfxfile::Volume(g_loops.grid, -34.0f + 5.0f * blades);

    int running = 0;
    for (int i = 0; i < 4; ++i) running += Running(i) ? 1 : 0;
    if (running > 0 && g_loops.compressor == kInvalidVoice) g_loops.compressor = sfxfile::Loop("compresor_loop", -24.0f, 2.5f);
    if (running == 0) StopLoop(g_loops.compressor, 1.4f);

    const bool flowing = s.helio > 0 && s.blade[1] && s.lamp1 && s.gradient > 1.0f;
    if (flowing && g_loops.helium == kInvalidVoice) g_loops.helium = sfxfile::Loop("helio_flujo_loop", -22.0f, 1.8f);
    if (!flowing) StopLoop(g_loops.helium, 1.2f);
}

void StopAllLoops() {
    StopLoop(g_loops.grid);
    StopLoop(g_loops.rotary);
    StopLoop(g_loops.turbo);
    StopLoop(g_loops.helium);
    StopLoop(g_loops.compressor);
    StopLoop(g_loops.machine);
    StopLoop(g_loops.rotaryStart);
    StopLoop(g_loops.turboStart);
    g_loops = Loops{};
}

dx::XMMATRIX BaseRotation(const GameObject& node) {
    return dx::XMMatrixRotationRollPitchYaw(dx::XMConvertToRadians(node.transform.rotation[0]),
                                            dx::XMConvertToRadians(node.transform.rotation[1]),
                                            dx::XMConvertToRadians(node.transform.rotation[2]));
}

void WriteRotation(GameObject& node, const dx::XMMATRIX& r) {
    const dx::XMFLOAT3 e = EulerDegreesOf(r);
    node.transform.rotation[0] = e.x;
    node.transform.rotation[1] = e.y;
    node.transform.rotation[2] = e.z;
}

enum class Kind { Switch, Blade, Wheel, Dial, Lever, Press, Flap, Stick };

class Control : public Interactable {
public:
    Control(GameObject* node, Kind kind, int maxValue, float unit, std::function<int()> get,
            std::function<bool(int)> set)
        : m_node(node), m_kind(kind), m_max(maxValue), m_unit(unit), m_get(std::move(get)), m_set(std::move(set)) {
        for (int i = 0; i < 3; ++i) {
            m_pos[i] = node->transform.position[i];
            m_rot[i] = node->transform.rotation[i];
        }
        m_shown = static_cast<float>(m_get());
    }

    bool InteractEnabled() const override { return g_active; }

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
        Apply();
    }

private:
    void Apply() {
        const dx::XMMATRIX base = dx::XMMatrixRotationRollPitchYaw(
            dx::XMConvertToRadians(m_rot[0]), dx::XMConvertToRadians(m_rot[1]), dx::XMConvertToRadians(m_rot[2]));
        const float a = dx::XMConvertToRadians(m_unit * m_shown);
        switch (m_kind) {
        case Kind::Switch:
        case Kind::Flap:
            WriteRotation(*m_node, dx::XMMatrixRotationX(a) * base);
            break;
        case Kind::Stick: {
            const float tilt = m_shown <= 1.0f ? m_shown : 3.0f - 2.0f * m_shown;
            WriteRotation(*m_node, dx::XMMatrixRotationX(dx::XMConvertToRadians(m_unit) * tilt) * base);
            break;
        }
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

    GameObject* m_node;
    Kind m_kind;
    int m_max;
    float m_unit;
    std::function<int()> m_get;
    std::function<bool(int)> m_set;
    float m_pos[3]{};
    float m_rot[3]{};
    float m_shown = 0.0f;
};

void Bind(const std::string& name, Kind kind, int maxValue, float unit, std::function<int()> get,
          std::function<bool(int)> set) {
    GameObject* node = Mando(name);
    if (!node) {
        Log::Warn(L"[f1] no esta el mando " + Utf8ToWide(name));
        return;
    }
    auto control = std::make_unique<Control>(node, kind, maxValue, unit, std::move(get), std::move(set));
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
    g_bound.insert(name);
}

void BindNeedle(const std::string& name, std::function<float()> value) {
    GameObject* node = Mando(name);
    if (!node) {
        Log::Warn(L"[f1] no esta la aguja " + Utf8ToWide(name));
        return;
    }
    g_bound.insert(name);
    const dx::XMMATRIX base = BaseRotation(*node);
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
        WriteRotation(*node, m);
    });
}

bool EndsWith(const std::string& text, const char* tail) {
    const std::string t = tail;
    return text.size() >= t.size() && text.compare(text.size() - t.size(), t.size(), t) == 0;
}

void BindGeneric() {
    GameObject* root = FindByPath(SceneService::MutableRoots(), "Mandos");
    if (!root) return;
    int needleIndex = 0;
    for (const auto& child : root->children) {
        if (!child || child->meshPath.empty()) continue;
        const std::string name = child->name;
        if (g_bound.count(name) || name.rfind("Compuerta", 0) == 0 || fase2::Owns(name) || fase3::Owns(name) || fase4::Owns(name) || finales::OwnsControl(name)) continue;
        const std::string mesh = WideToUtf8(child->meshPath);
        const bool table = name.rfind("Mesa_", 0) == 0 || name.rfind("Fase", 0) == 0 || name.rfind("Haz_", 0) == 0 ||
                           name.rfind("Disparo", 0) == 0;
        auto state = std::make_shared<int>(0);
        auto get = [state] { return *state; };
        if (EndsWith(mesh, "vaguja.strmesh")) {
            const float phase = 0.7f * static_cast<float>(needleIndex++);
            BindNeedle(name, [phase] {
                if (BladesClosed() == 0) return 0.0f;
                return 0.32f + 0.04f * std::sin(g_clock * 0.9f + phase);
            });
        } else if (EndsWith(mesh, "vinterruptor.strmesh")) {
            Bind(name, Kind::Switch, 1, 55.0f, get, [state](int v) {
                *state = v;
                sfxfile::Play(v ? "interruptor_on" : "interruptor_off", -6.0f);
                return true;
            });
        } else if (EndsWith(mesh, "vcuchilla.strmesh")) {
            *state = 1;
            Bind(name, Kind::Blade, 1, -75.0f, get, [state](int v) {
                *state = v;
                sfxfile::Play(v ? "cuchilla_cierra" : "cuchilla_abre", -6.0f);
                return true;
            });
        } else if (EndsWith(mesh, "vvolante.strmesh")) {
            Bind(name, Kind::Wheel, 1, 180.0f, get, [state](int v) {
                *state = v;
                sfxfile::Play(v ? "valvula_abre" : "valvula_cierra", -6.0f);
                return true;
            });
        } else if (EndsWith(mesh, "vdial.strmesh")) {
            Bind(name, Kind::Dial, 4, 54.0f, get, [state](int v) {
                *state = v;
                sfxfile::Play("perilla", -6.0f);
                return true;
            });
        } else if (EndsWith(mesh, "vpalanca.strmesh")) {
            Bind(name, Kind::Lever, 4, table ? 0.036f : 0.0576f, get, [state](int v) {
                *state = v;
                sfxfile::Play(v ? "palanca_sube" : "palanca_baja", -6.0f);
                return true;
            });
        } else if (EndsWith(mesh, "vboton_rojo.strmesh") || EndsWith(mesh, "vboton_verde.strmesh")) {
            Bind(name, Kind::Press, 1, -0.008f, get, [state](int v) {
                *state = v;
                sfxfile::Play("boton_pulsa", -6.0f);
                if (v) After(0.18f, [state] { *state = 0; });
                return true;
            });
        } else if (EndsWith(mesh, "vtapa_fase.strmesh")) {
            Bind(name, Kind::Flap, 1, -100.0f, get, [state](int v) {
                *state = v;
                sfxfile::Play("tapa_levanta", -6.0f);
                return true;
            });
        } else if (EndsWith(mesh, "vjoystick.strmesh")) {
            Bind(name, Kind::Stick, 2, 18.0f, get, [state](int v) {
                *state = v;
                sfxfile::Play("palanca_baja", -8.0f);
                return true;
            });
        } else if (EndsWith(mesh, "vllave.strmesh")) {
            Bind(name, Kind::Wheel, 1, 90.0f, get, [state](int v) {
                *state = v;
                sfxfile::Play("interruptor_on", -7.0f);
                return true;
            });
        }
    }
}

float VacuumNeedle(float delay) { return 1.0f - Clamp01((g_sim.vacuum - delay) / (kVacuumTotal - delay)); }

void BuildControls() {
    Sim& s = g_sim;
    for (int i = 0; i < 3; ++i) {
        for (const char* prefix : {"Potencia_Cuchilla", "Mesa_Linea"}) {
            const bool blade = prefix[0] == 'P';
            Bind(prefix + std::to_string(i + 1), blade ? Kind::Blade : Kind::Switch, 1, blade ? -75.0f : 55.0f,
                 [i, &s] { return s.blade[i] ? 1 : 0; }, [i](int v) {
                     SetBlade(i, v == 1);
                     return true;
                 });
        }
        for (const char* prefix : {"Refri_Valvula", "Mesa_Valvula"}) {
            Bind(prefix + std::to_string(i + 1), Kind::Wheel, 1, 180.0f, [i, &s] { return s.valve[i] ? 1 : 0; },
                 [i](int v) {
                     SetValve(i, v == 1);
                     return true;
                 });
        }
    }
    Bind("Emergencia_Corte1", Kind::Blade, 1, -75.0f, [&s] { return s.cut ? 1 : 0; }, [](int v) {
        SetCut(v == 1);
        return true;
    });
    for (int i = 0; i < 2; ++i) {
        Bind("Emergencia_Criogenico" + std::to_string(i + 1), Kind::Wheel, 1, 90.0f, [i, &s] { return s.cryo[i] ? 1 : 0; },
             [i](int v) {
                 SetCryoValve(i, v == 1);
                 return true;
             });
    }
    Bind("Fase1_Vacio", Kind::Switch, 1, 55.0f, [&s] { return s.vacuumSwitch ? 1 : 0; }, [](int v) {
        SetVacuumSwitch(v == 1);
        return true;
    });
    Bind("Compuerta_Palanca", Kind::Lever, 1, 0.32f, [&s] { return s.gate ? 0 : 1; }, [](int v) {
        SetGate(v == 0);
        return true;
    });
    Bind("Fase1_Helio", Kind::Wheel, 3, 90.0f, [&s] { return s.helio; }, [](int v) { return SetHelio(v); });
    for (int i = 0; i < 4; ++i) {
        const std::string n = std::to_string(i + 1);
        Bind("Mesa_Bomba" + n + "_Marcha", Kind::Switch, 1, 55.0f, [i, &s] { return s.pump[i] ? 1 : 0; }, [i](int v) {
            SetPump(i, v == 1);
            return true;
        });
        Bind("Mesa_Bomba" + n + "_Caudal", Kind::Dial, 4, 54.0f, [i, &s] { return s.flow[i]; }, [i](int v) {
            SetFlow(i, v, true);
            return true;
        });
        Bind("Bomba" + n + "_Caudal", Kind::Lever, 4, 0.0576f, [i, &s] { return s.flow[i]; }, [i](int v) {
            SetFlow(i, v);
            return true;
        });
    }

    const char* const injectors[] = {"Iny1", "Iny2", "Iny4", "Iny5", "InyAxial", "Emergencia"};
    for (int i = 0; i < 6; ++i) {
        const float delay = 5.0f * static_cast<float>(i);
        BindNeedle(std::string(injectors[i]) + "_Presion_Aguja", [delay] { return VacuumNeedle(delay); });
    }
    BindNeedle("Fase1_Temperatura_Aguja", [&s] { return s.gradient / 100.0f; });
    BindNeedle("Potencia_Fase1_Aguja", [&s] {
        int pumps = 0;
        for (int i = 0; i < 4; ++i) pumps += Running(i) ? 1 : 0;
        return (BladesClosed() + 0.5f * pumps + (s.vacuumSwitch ? 1.0f : 0.0f)) / 6.0f;
    });
    for (int i = 0; i < 3; ++i) {
        BindNeedle("Tanque" + std::to_string(i + 1) + "_Nivel_Aguja", [i, &s] { return s.tank[i]; });
        BindNeedle("Mesa_Tanque" + std::to_string(i + 1) + "_Aguja", [i, &s] { return s.tank[i]; });
    }
    for (int i = 0; i < 4; ++i) {
        const std::string n = std::to_string(i + 1);
        BindNeedle("Bomba" + n + "_Presion_Aguja", [i, &s] { return Running(i) ? 0.25f + 0.15f * s.flow[i] : 0.0f; });
        BindNeedle("Mesa_Bomba" + n + "_Presion_Aguja", [i, &s] { return Running(i) ? 0.25f + 0.15f * s.flow[i] : 0.0f; });
        BindNeedle("Bomba" + n + "_Temperatura_Aguja", [i, &s] { return s.heat[i]; });
    }
    g_portal = FindByPath(SceneService::MutableRoots(), "Visibilidad/Abertura_Puerta_Emergencia");
    if (GameObject* leaf = Mando("Compuerta_Hoja")) {
        const float baseY = leaf->transform.position[1];
        struct Door {
            float pos = 1.0f;
            float vel = 0.0f;
            float prevGoal = 1.0f;
            bool falling = false;
        };
        auto door = std::make_shared<Door>();
        g_animators.push_back([leaf, baseY, door, &s](float dt) {
            const float goal = s.gate ? 1.0f : 0.0f;
            Door& d = *door;
            if (goal > 0.5f) {
                // Subir es un motor: suave y sin rebote.
                d.falling = false;
                d.vel = 0.0f;
                d.pos += (1.0f - d.pos) * (1.0f - std::exp(-5.0f * dt));
            } else {
                // Bajar es caer: sale con un empujon ligero (ease in), acelera con la gravedad y
                // al llegar al suelo choca fuerte, rebota un poco y vuelve a caer, cada vez con
                // menos fuerza hasta quedarse quieta. Unidades: recorrido completo = 1.
                if (d.prevGoal > 0.5f && d.pos > 0.0f) {
                    d.falling = true;
                    d.vel = -0.6f;
                }
                if (d.falling) {
                    d.vel -= 16.0f * dt;
                    d.pos += d.vel * dt;
                    if (d.pos <= 0.0f) {
                        d.pos = 0.0f;
                        const float hit = -d.vel;
                        if (hit > 0.5f) {
                            d.vel = hit * 0.28f;
                            Views::Shake(0.004f + 0.018f * std::min(hit / 5.5f, 1.0f), 0.2f + 0.3f * std::min(hit / 5.5f, 1.0f));
                        } else {
                            d.vel = 0.0f;
                            d.falling = false;
                        }
                    }
                }
            }
            d.prevGoal = goal;
            leaf->transform.position[1] = baseY + kDoorTravel * d.pos;
            leaf->active = d.pos < 0.98f;
            if (g_portal) g_portal->active = d.pos > 0.02f;
        });
    }
    g_lamp = Mando("Compuerta_Luz");

    BindGeneric();
}

void BuildSteps() {
    Sim& s = g_sim;
    g_steps.clear();

    Step grid;
    grid.title = "RESTORE THE GRID";
    grid.text = "Everything is dark. In the power room, close the third switch to bring the grid up.";
    grid.tasks.push_back({"Potencia_Lineas", "Potencia_Cuchilla3", 0.07f, [&s] { return s.blade[2]; }});
    grid.brief = "Close the third switch";
    g_steps.push_back(grid);

    Step power;
    power.title = "POWER UP";
    power.text = "The monitors have no signal. In the power room, close switches 1 and 2.";
    for (int i = 0; i < 2; ++i) {
        power.tasks.push_back({"Potencia_Lineas", "Potencia_Cuchilla" + std::to_string(i + 1), 0.07f, [i, &s] { return s.blade[i]; }});
    }
    power.brief = "Connect lines 1 and 2";
    g_steps.push_back(power);

    Step gate;
    gate.title = "CLOSE THE GATE";
    gate.text = "In the rear view, pull the lever next to the back door.";
    gate.tasks.push_back({"Compuerta", "Compuerta_Palanca", 0.07f, [&s] { return !s.gate; }});
    gate.brief = "Close the back gate";
    g_steps.push_back(gate);

    Step vac;
    vac.title = "START THE VACUUM";
    vac.text = "In the start-up zone, flip the switch on the first plate. The camera shows the tube pressure dropping.";
    vac.tasks.push_back({"Mesa_Encendido", "Fase1_Vacio", 0.045f, [&s] { return s.vacuumSwitch; }});
    vac.wait = [&s] { return s.lamp1; };
    vac.brief = "Start the vacuum and wait";
    g_steps.push_back(vac);

    Step pumps;
    pumps.title = "START THE PUMPS";
    pumps.text = "In the cooling zone, flip the four pump switches.";
    for (int i = 0; i < 4; ++i) {
        pumps.tasks.push_back({"Mesa_Refri", "Mesa_Bomba" + std::to_string(i + 1) + "_Marcha", 0.05f, [i, &s] { return s.pump[i]; }});
    }
    pumps.brief = "Start all 4 pumps";
    g_steps.push_back(pumps);

    Step flow;
    flow.title = "SET THE FLOW";
    flow.text = "Turn each flow dial to the third mark. Higher overheats the pump.";
    for (int i = 0; i < 4; ++i) {
        flow.tasks.push_back({"Mesa_Refri", "Mesa_Bomba" + std::to_string(i + 1) + "_Caudal", 0.05f, [i, &s] { return s.flow[i] == 2 || s.flow[i] == 3; }});
    }
    flow.brief = "All 4 dials to mark 3";
    g_steps.push_back(flow);

    Step valves;
    valves.title = "OPEN THE VALVES";
    valves.text = "Open the three valves in the cooling wheel row.";
    for (int i = 0; i < 3; ++i) {
        valves.tasks.push_back({"Mesa_Refri", "Mesa_Valvula" + std::to_string(i + 1), 0.07f, [i, &s] { return s.valve[i]; }});
    }
    valves.brief = "Open all 3 valves";
    g_steps.push_back(valves);

    const char* titles[3] = {"COOL TO 80 K", "COOL TO 4.5 K", "COOL TO 1.9 K"};
    const char* texts[3] = {"Turn the first plate wheel to notch 1 and wait for 80 K. The camera shows the temperature on the center monitor.",
                            "Turn the wheel to notch 2 and wait for 4.5 K. If the gradient passes 75 K, the helium backs off. The camera shows the temperature on the center monitor.",
                            "Turn the wheel to notch 3 and wait for 1.9 K. The camera shows the temperature on the center monitor."};
    for (int k = 0; k < 3; ++k) {
        Step cool;
        cool.title = titles[k];
        cool.text = texts[k];
        cool.tasks.push_back({"Mesa_Encendido", "Fase1_Helio", 0.07f, [k, &s] { return s.helio >= k + 1; }});
        if (k == 0) cool.wait = [&s] { return s.temp <= 88.0f; };
        if (k == 1) cool.wait = [&s] { return s.temp <= 4.7f; };
        if (k == 2) cool.wait = [&s] { return s.lamp2; };
        const char* briefs[3] = {"Helium to notch 1: 80 K", "Helium to notch 2: 4.5 K", "Helium to notch 3: 1.9 K"};
        cool.brief = briefs[k];
        g_steps.push_back(cool);
    }

    Step hold;
    hold.title = "HOLD THE TEMPERATURE";
    hold.text = "Leave everything as is for a few seconds. Pumps 3 and 4 need flow of two or more.";
    hold.wait = [&s] { return s.lamp3; };
    hold.brief = "Hold everything a few seconds";
    g_steps.push_back(hold);
}

bool StepComplete(const Step& step) {
    for (const Task& task : step.tasks) {
        if (!task.done()) return false;
    }
    return !step.wait || step.wait();
}

int CurrentStep() {
    if (g_sim.done) return static_cast<int>(g_steps.size());
    for (size_t i = 0; i < g_steps.size(); ++i) {
        if (!StepComplete(g_steps[i])) return static_cast<int>(i);
    }
    return static_cast<int>(g_steps.size());
}

const Task* PendingTask(const Step& step) {
    for (const Task& task : step.tasks) {
        if (!task.done()) return &task;
    }
    if (step.hasLook && !g_seen.count(step.look.box)) return &step.look;
    return nullptr;
}

std::string PlaceFor(const Task& task) {
    GameObject* box = focusnav::FindBox(task.box);
    if (!box || !box->parent) return std::string();
    const std::string group = box->parent->name;
    const std::string& current = Views::Current();
    if (current == group) return std::string();
    const GameObject* here = focusnav::FindBox(current);
    if (here && here->parent && here->parent->name == group) return std::string();
    return group;
}

const char* ZoneName(const std::string& box) {
    if (box == "Mesa_Potencia") return "POWER";
    if (box == "Mesa_Refri") return "COOLING";
    if (box == "Mesa_Encendido") return "START-UP";
    if (box == "Compuerta") return "GATE";
    if (box == "Monitor2") return "MONITORS";
    if (box == "Potencia_Lineas") return "SWITCHES";
    return "";
}

std::string SpotLabel(const std::string& id) {
    for (const mapa2::Spot& spot : mapa2::kSpots) {
        if (id == spot.id) return spot.label;
    }
    return id;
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
    const float a = 0.45f + 0.55f * pulse;
    const UiColor line{1.0f, 0.80f, 0.30f, a};
    const UiColor glow{1.0f, 0.74f, 0.20f, 0.05f + 0.10f * pulse};
    const float w = x1 - x0;
    const float h = y1 - y0;
    ui.AddRect(UiRect{x0, y0, w, h}, glow);
    const float len = std::max(3.0f, std::min(w, h) * 0.35f);
    for (int i = 0; i < 4; ++i) {
        const float cx = (i & 1) ? x1 : x0;
        const float cy = (i & 2) ? y1 : y0;
        const bool right = (i & 1) != 0;
        const bool down = (i & 2) != 0;
        ui.AddRect(UiRect{right ? cx - len : cx, down ? cy - 1.0f : cy, len, 1.0f}, line);
        ui.AddRect(UiRect{right ? cx - 1.0f : cx, down ? cy - len : cy, 1.0f, len}, line);
    }
}

bool GuideRect(const Task& task, float w, float h, const dx::XMMATRIX& vp, const GameObject& camera, float& x0, float& y0,
               float& x1, float& y1) {
    const std::string& current = Views::Current();
    GameObject* box = focusnav::FindBox(task.box);
    if (!box) return false;
    const std::string group = box->parent ? box->parent->name : std::string();
    if (current == task.box) {
        if (task.node.empty()) return false;
        const GameObject* node = Mando(task.node);
        if (!node) return false;
        const dx::XMFLOAT3 p = ComputeWorldPosition(*node);
        const dx::XMMATRIX cam = ComputeWorldMatrix(camera);
        dx::XMFLOAT3 right{};
        dx::XMStoreFloat3(&right, dx::XMVector3Normalize(cam.r[0]));
        const dx::XMFLOAT3 q{p.x + right.x * task.radius, p.y + right.y * task.radius, p.z + right.z * task.radius};
        float cx = 0, cy = 0, rx = 0, ry = 0;
        if (!Project(vp, p, w, h, cx, cy) || !Project(vp, q, w, h, rx, ry)) return false;
        const float r = std::max(7.0f, std::fabs(rx - cx) * 1.4f);
        x0 = cx - r;
        x1 = cx + r;
        y0 = cy - r;
        y1 = cy + r;
        return true;
    }
    if (current == group) {
        const dx::XMMATRIX m = ComputeWorldMatrix(*box);
        float lx = 1e9f, ly = 1e9f, hx = -1e9f, hy = -1e9f;
        for (int i = 0; i < 8; ++i) {
            const dx::XMVECTOR local = dx::XMVectorSet((i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f, (i & 4) ? 0.5f : -0.5f, 1.0f);
            dx::XMFLOAT3 p{};
            dx::XMStoreFloat3(&p, dx::XMVector3TransformCoord(local, m));
            float sx = 0, sy = 0;
            if (!Project(vp, p, w, h, sx, sy)) return false;
            lx = std::min(lx, sx);
            hx = std::max(hx, sx);
            ly = std::min(ly, sy);
            hy = std::max(hy, sy);
        }
        x0 = lx;
        x1 = hx;
        y0 = ly;
        y1 = hy;
        return true;
    }
    return false;
}

std::string RouteHint(const Task& task) {
    const std::string& current = Views::Current();
    GameObject* box = focusnav::FindBox(task.box);
    if (!box) return std::string();
    const std::string group = box->parent ? box->parent->name : std::string();
    if (current == task.box) return std::string();
    if (current == group) return task.node.empty() ? std::string("Click the highlighted monitor") : std::string();
    const GameObject* here = focusnav::FindBox(current);
    if (here && here->parent && here->parent->name == group) {
        return std::string("Use the arrows (A / D) to the ") + ZoneName(task.box);
    }
    return std::string("Press BACK or the MAP button and go to ") + SpotLabel(group) + ", " + ZoneName(task.box) + " zone";
}

void UpdateGuide() {
    const int index = CurrentStep();
    const bool finished = index >= static_cast<int>(g_steps.size());
    const Step* step = finished ? nullptr : &g_steps[static_cast<size_t>(index)];
    g_curIndex = index;
    g_curTask = step ? PendingTask(*step) : nullptr;
    g_place = g_curTask ? PlaceFor(*g_curTask) : std::string();
    if (finished) {
        g_objTitle = "PHASE 1 COMPLETE";
        g_objText.clear();
    } else {
        g_objTitle = "STEP " + std::to_string(index + 1) + "/" + std::to_string(g_steps.size()) + "  " + step->title;
        g_objText = step->text;
        if (g_curTask) {
            const std::string route = RouteHint(*g_curTask);
            if (!route.empty()) g_objText += " " + route + ".";
        }
    }
    if (index != g_hintStep) {
        g_hintStep = index;
        g_hintLeft = 6.0f;
    }
    SetMapButtonGlow(!g_place.empty());
}

void DrawGuide(float dt) {
    if (g_toast.left > 0.0f) g_toast.left -= dt;
    if (g_hintLeft > 0.0f) g_hintLeft -= dt;
    const bool shown = !GameFlow::Paused() && GameFlow::Current() == GameFlow::Stage::Playing && !Views::Cinematic();
    GameObject* guideOwner = FindByPath(SceneService::MutableRoots(), "Mandos");
    if (guideOwner) ghost_frame::ShowGuide(*guideOwner, nullptr);
    if (!shown) return;

    UiDrawList& ui = UiService::Frame();
    const float w = UiService::Width();
    const float h = UiService::Height();
    const int index = g_curIndex;
    const bool finished = index >= static_cast<int>(g_steps.size());

    const GameObject* camera = FindActiveCamera(SceneService::Roots());
    bool guided = false;
    if (g_curTask && guideOwner && !view_travel::Busy()) {
        const GameObject* guideTarget = nullptr;
        const GameObject* box = focusnav::FindBox(g_curTask->box);
        const std::string& current = Views::Current();
        if (current == g_curTask->box) {
            if (!g_curTask->node.empty()) guideTarget = Mando(g_curTask->node);
        } else if (box && box->parent && box->parent->name == current) {
            guideTarget = box;
        }
        if (guideTarget) guided = ghost_frame::ShowGuide(*guideOwner, guideTarget);
    }
    if (!guided && g_curTask && camera && camera->camera && !view_travel::Busy() && h > 0.0f) {
        const dx::XMMATRIX vp = ComputeGameCameraView(*camera) *
                                ComputeGameCameraProjection(*camera->camera, ProjectType::Project3D, w / h);
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        if (GuideRect(*g_curTask, w, h, vp, *camera, x0, y0, x1, y1)) Gold(ui, x0, y0, x1, y1);
    }

    const UiColor gold{1.0f, 0.80f, 0.30f, 1.0f};
    float y = SafeArea::Get().top + 7.0f;
    const float x = 6.0f;

    if (finished && g_hintLeft > 0.0f) {
        chip::Draw(ui, x, y, "PHASE 1 COMPLETE", gold, std::min(1.0f, g_hintLeft));
        y += chip::kHeight + 4.0f;
    }

    if (g_toast.left > 0.0f && !g_toast.text.empty()) {
        const UiColor c = g_toast.good ? UiColor{0.45f, 1.0f, 0.55f, 1.0f} : UiColor{1.0f, 0.45f, 0.35f, 1.0f};
        chip::Draw(ui, x, y, g_toast.text, c, std::min(1.0f, g_toast.left));
    }
}

void MakeMonitors() {}

void MonText(UiDrawList& ui, int x, int y, const std::string& text, const UiColor& color) {
    ui.AddText(static_cast<float>(x), static_cast<float>(y), text, color, 1);
}

void MonBar(UiDrawList& ui, int x, int y, int w, int h, float frac, const UiColor& color) {
    ui.AddRectOutline(UiRect{float(x), float(y), float(w), float(h)}, UiColor{0.35f, 0.5f, 0.62f, 1.0f}, 1.0f);
    ui.AddRect(UiRect{float(x + 1), float(y + 1), float((w - 2) * Clamp01(frac)), float(h - 2)}, color);
}

bool ScreenPower() { return GridUp() && g_sim.cut; }

void TimeTag(UiDrawList& ui, int width) {
    if (g_scale < 1.5f) return;
    const std::string tag = "TIME x8";
    const bool on = std::fmod(g_clock, 1.0f) < 0.7f;
    ui.AddText(static_cast<float>(width - 4 - MeasureTextWidth(tag, 1)), 2.0f, tag,
               on ? UiColor{1.0f, 0.80f, 0.30f, 1.0f} : UiColor{0.6f, 0.5f, 0.2f, 1.0f}, 1);
}

std::string FitText(std::string text, int pixels) {
    while (!text.empty() && MeasureTextWidth(text, 1) > pixels) text.pop_back();
    return text;
}

std::string StatusLine() {
    const Sim& s = g_sim;
    char buf[96];
    if (s.done) return "PHASE 1 COMPLETE";
    if (!s.blade[2]) return "CLOSE SWITCH 3 IN THE POWER ROOM";
    if (!s.blade[0] || !s.blade[1]) return "CLOSE SWITCHES 1 AND 2";
    if (s.gate && !s.lamp1) {
        if (s.vacuumSwitch && s.vacuum >= kRotaryEnd - 0.01f) return "LEAK: CLOSE THE REAR GATE";
        return "CLOSE THE REAR GATE";
    }
    if (!s.vacuumSwitch && !s.lamp1) return "START THE VACUUM";
    if (!s.lamp1) {
        std::snprintf(buf, sizeof(buf), "VACUUM %d%%  WAIT %d S", static_cast<int>(100.0f * s.vacuum / kVacuumTotal),
                      static_cast<int>(std::ceil(kVacuumTotal - s.vacuum)));
        return buf;
    }
    int pumps = 0;
    bool flows = true;
    bool valves = true;
    for (int i = 0; i < 4; ++i) {
        pumps += s.pump[i] ? 1 : 0;
        flows = flows && (s.flow[i] == 2 || s.flow[i] == 3);
    }
    for (int i = 0; i < 3; ++i) valves = valves && s.valve[i];
    if (!s.lamp2) {
        if (pumps < 4) return "START ALL FOUR PUMPS";
        if (!flows) return "SET EVERY FLOW TO MARK 3";
        if (!valves) return "OPEN THE THREE VALVES";
        const int want = s.temp <= 4.7f ? 3 : (s.temp <= 88.0f ? 2 : 1);
        if (s.helio < want) {
            if (s.lock > 0.0f) {
                std::snprintf(buf, sizeof(buf), "HELIUM LOCKED  WAIT %d S", static_cast<int>(std::ceil(s.lock)));
                return buf;
            }
            std::snprintf(buf, sizeof(buf), "HELIUM WHEEL TO NOTCH %d", want);
            return buf;
        }
        if (s.cooling) {
            std::snprintf(buf, sizeof(buf), "COOLING %.1f K TO %.1f K", s.temp, HelioTarget(s.helio));
            return buf;
        }
        return "NO FLOW: CHECK PUMPS AND VALVES";
    }
    if (!s.lamp3) {
        std::snprintf(buf, sizeof(buf), "HOLDING  %d OF %d S", static_cast<int>(s.stable), static_cast<int>(kStableSeconds));
        return buf;
    }
    return "STABLE";
}

void DrawTemperatureScreen() {
    const Sim& s = g_sim;
    const bool power = GridUp() && (s.blade[0] || s.blade[1]) && s.cut;
    if (!power) return;
    UiDrawList* list = pantallas::Claim("Monitor3");
    if (!list) return;
    UiDrawList& ui = *list;
    if (s.done) {
        fase2::DrawMonitor(ui);
        return;
    }
    const UiColor head{0.45f, 0.85f, 1.0f, 1.0f};
    const UiColor ok{0.45f, 1.0f, 0.55f, 1.0f};
    const UiColor bad{1.0f, 0.4f, 0.32f, 1.0f};
    const UiColor dim{0.62f, 0.7f, 0.78f, 1.0f};
    const UiColor gold{1.0f, 0.80f, 0.30f, 1.0f};
    char buf[64];
    MonText(ui, 4, 2, "TUBE TEMPERATURE", head);
    TimeTag(ui, 180);
    std::snprintf(buf, sizeof(buf), "%.1f K", s.temp);
    ui.AddText(4.0f, 11.0f, buf, s.lamp2 ? ok : gold, 2);
    MonText(ui, 104, 11, "GRADIENT", dim);
    std::snprintf(buf, sizeof(buf), "%.0f K", s.gradient);
    MonText(ui, 104, 21, buf, s.gradient > kGradientLimit ? bad : gold);
    std::snprintf(buf, sizeof(buf), "NOTCH %d   GOAL %.1f K", s.helio, HelioTarget(s.helio));
    MonText(ui, 4, 28, s.helio > 0 ? buf : "HELIUM IDLE", dim);
    MonBar(ui, 4, 37, 172, 5, s.temp / 600.0f, s.lamp2 ? ok : gold);
    MonText(ui, 4, 43, "0.0 K", dim);
    const std::string top = "600.0 K";
    MonText(ui, 176 - MeasureTextWidth(top, 1), 43, top, dim);
}

void DrawVacuumScreen() {
    if (!ScreenPower() || fase2::Done()) return;
    int w = 0;
    int h = 0;
    if (!pantallas::Size("Pantalla_Iny2", w, h)) return;
    UiDrawList* list = pantallas::Claim("Pantalla_Iny2");
    if (!list) return;
    UiDrawList& ui = *list;
    const Sim& s = g_sim;
    const UiColor head{0.45f, 0.85f, 1.0f, 1.0f};
    const UiColor ok{0.45f, 1.0f, 0.55f, 1.0f};
    const UiColor dim{0.62f, 0.7f, 0.78f, 1.0f};
    const UiColor gold{1.0f, 0.80f, 0.30f, 1.0f};
    const UiColor bad{1.0f, 0.4f, 0.32f, 1.0f};
    char buf[64];
    MonText(ui, 4, 2, "INJECTOR 2  VACUUM", head);
    TimeTag(ui, w);
    std::snprintf(buf, sizeof(buf), "%.1e", PressureOf(s.vacuum));
    ui.AddText(4.0f, 13.0f, buf, s.lamp1 ? ok : gold, 2);
    MonText(ui, 4, 30, "MBAR", dim);
    const bool pumpsOn = s.vacuumSwitch && s.blade[0];
    const bool leak = s.gate && s.vacuum >= kRotaryEnd - 0.01f && !s.lamp1;
    std::string stage = "PUMPS OFF";
    if (s.lamp1) {
        stage = "HIGH VACUUM";
    } else if (pumpsOn) {
        stage = s.vacuum < kRotaryEnd ? "ROTARY PUMP" : (s.vacuum < kTurboEnd ? "TURBO PUMP" : "ION PUMP");
    }
    MonText(ui, w - 4 - MeasureTextWidth(stage, 1), 30, stage, leak ? bad : dim);
    const int barW = w - 8;
    MonBar(ui, 4, 40, barW, 6, s.vacuum / kVacuumTotal, leak ? bad : (s.lamp1 ? ok : gold));
    ui.AddRect(UiRect{static_cast<float>(4 + barW * kRotaryEnd / kVacuumTotal), 39.0f, 1.0f, 8.0f}, dim);
    ui.AddRect(UiRect{static_cast<float>(4 + barW * kTurboEnd / kVacuumTotal), 39.0f, 1.0f, 8.0f}, dim);
    std::string line = "STANDBY";
    if (s.lamp1) {
        line = "VACUUM COMPLETE";
    } else if (leak) {
        line = "LEAK: CLOSE THE GATE";
    } else if (pumpsOn) {
        std::snprintf(buf, sizeof(buf), "%d%%   WAIT %d S", static_cast<int>(100.0f * s.vacuum / kVacuumTotal),
                      static_cast<int>(std::ceil(kVacuumTotal - s.vacuum)));
        line = buf;
    }
    MonText(ui, 4, h - 10, FitText(line, w - 8), leak ? bad : (s.lamp1 ? ok : gold));
}

void DrawOverviewScreen() {
    if (!ScreenPower() || fase2::Done()) return;
    int w = 0;
    int h = 0;
    if (!pantallas::Size("Pantalla_Colision", w, h)) return;
    UiDrawList* list = pantallas::Claim("Pantalla_Colision");
    if (!list) return;
    UiDrawList& ui = *list;
    const Sim& s = g_sim;
    if (s.done) {
        fase2::DrawOverview(ui, w, h);
        return;
    }
    const UiColor head{0.45f, 0.85f, 1.0f, 1.0f};
    const UiColor ok{0.45f, 1.0f, 0.55f, 1.0f};
    const UiColor dim{0.62f, 0.7f, 0.78f, 1.0f};
    const UiColor gold{1.0f, 0.80f, 0.30f, 1.0f};
    const UiColor line{0.35f, 0.5f, 0.62f, 1.0f};
    char buf[64];
    const int total = static_cast<int>(g_steps.size());
    const int index = std::min(g_curIndex, total);
    std::snprintf(buf, sizeof(buf), "PHASE 1  %d/%d", std::min(index + 1, total), total);
    MonText(ui, 4, 2, buf, head);
    const int headW = MeasureTextWidth(buf, 1) + 12;
    const std::string title = index < total ? g_steps[static_cast<size_t>(index)].title : "COMPLETE";
    MonText(ui, w - 4 - MeasureTextWidth(FitText(title, w - 8 - headW), 1), 2, FitText(title, w - 8 - headW), gold);

    const float pulse = 0.5f + 0.5f * std::sin(g_clock * 6.0f);
    const float segW = static_cast<float>(w - 8) / static_cast<float>(std::max(total, 1));
    for (int i = 0; i < total; ++i) {
        const float x = 4.0f + segW * static_cast<float>(i);
        const bool done = i < index || s.done;
        ui.AddRectOutline(UiRect{x, 12.0f, segW - 2.0f, 5.0f}, line, 1.0f);
        if (done) ui.AddRect(UiRect{x + 1.0f, 13.0f, segW - 4.0f, 3.0f}, ok);
        if (i == index && !s.done) ui.AddRect(UiRect{x + 1.0f, 13.0f, segW - 4.0f, 3.0f}, UiColor{1.0f, 0.8f, 0.3f, 0.3f + 0.6f * pulse});
    }

    const int col = (w - 8) / 3;
    const int xa = 4;
    const int xb = 4 + col;
    const int xc = 4 + 2 * col;
    MonText(ui, xa, 21, "VACUUM", dim);
    MonText(ui, xb, 21, "TEMPERATURE", dim);
    MonText(ui, xc, 21, "HELIUM", dim);
    std::snprintf(buf, sizeof(buf), "%.1e", PressureOf(s.vacuum));
    MonText(ui, xa, 30, buf, s.lamp1 ? ok : gold);
    std::snprintf(buf, sizeof(buf), "%.1f K", s.temp);
    MonText(ui, xb, 30, buf, s.lamp2 ? ok : gold);
    std::snprintf(buf, sizeof(buf), "NOTCH %d/3", s.helio);
    MonText(ui, xc, 30, buf, s.helio == 3 ? ok : gold);
    MonBar(ui, xa, 39, col - 6, 4, s.vacuum / kVacuumTotal, s.lamp1 ? ok : gold);
    MonBar(ui, xb, 39, col - 6, 4, 1.0f - s.temp / 300.0f, s.lamp2 ? ok : gold);
    MonBar(ui, xc, 39, col - 6, 4, static_cast<float>(s.helio) / 3.0f, s.helio == 3 ? ok : gold);

    ui.AddRect(UiRect{0.0f, static_cast<float>(h - 12), static_cast<float>(w), 12.0f}, UiColor{0.0f, 0.0f, 0.0f, 0.7f});
    const std::string status = FitText(StatusLine(), w - 16);
    ui.AddRect(UiRect{4.0f, static_cast<float>(h - 8), 3.0f, 3.0f}, UiColor{1.0f, 0.8f, 0.3f, 0.35f + 0.65f * pulse});
    MonText(ui, 11, h - 9, status, s.done || s.lamp3 ? ok : gold);
}

void DrawMonitors() {
    DrawTemperatureScreen();
    DrawVacuumScreen();
    DrawOverviewScreen();
}

bool StartScene(int kind) {
    if (g_scene.phase != 0 || view_travel::Busy() || Views::Cinematic() || GameFlow::Paused() ||
        GameFlow::Current() != GameFlow::Stage::Playing)
        return false;
    GameObject* box = focusnav::FindBox(kind == 1 ? "Pantalla_Iny2" : "Monitor3");
    if (!box) return false;
    g_scene = SceneRun{};
    g_scene.kind = kind;
    g_scene.level = g_sim.helio;
    g_scene.target = box->name;
    g_scene.origin = Views::Current();
    if (g_scene.origin == g_scene.target) {
        Views::SetCinematic(true);
        g_scene.phase = 2;
        return true;
    }
    if (!focusnav::Enter(*box)) {
        g_scene = SceneRun{};
        return false;
    }
    g_scene.phase = 1;
    return true;
}

void EndScene() {
    Views::SetCinematic(false);
    g_scale = 1.0f;
    const std::string origin = g_scene.origin;
    const bool back = origin != g_scene.target && Views::Has(origin);
    g_scene = SceneRun{};
    if (back) {
        view_travel::Go(origin);
        g_scene.phase = 3;
    }
}

void UpdateScene(float dt) {
    SceneRun& c = g_scene;
    Sim& s = g_sim;
    if (c.phase == 0) {
        g_scale = 1.0f;
        if (g_wantVacuum > 0.0f) {
            g_wantVacuum -= dt;
            if (s.vacuumSwitch && s.blade[0] && s.cut && !s.lamp1 && StartScene(1)) g_wantVacuum = 0.0f;
        }
        if (g_tempWatch > 0.0f) {
            g_tempWatch -= dt;
            if (s.cooling && s.helio > 0 && StartScene(2)) g_tempWatch = 0.0f;
        }
        return;
    }
    if (c.phase == 3) {
        if (!view_travel::Busy()) c.phase = 0;
        return;
    }
    if (c.phase == 1) {
        if (view_travel::Busy()) return;
        if (Views::Current() != c.target) {
            c = SceneRun{};
            return;
        }
        Views::SetCinematic(true);
        c.phase = 2;
        c.time = 0.0f;
        c.still = 0.0f;
        return;
    }
    if (c.linger >= 0.0f) {
        g_scale = 1.0f;
        c.linger -= dt;
        if (c.linger <= 0.0f) EndScene();
        return;
    }
    g_scale = kScale;
    c.time += dt;
    bool finish = false;
    if (c.kind == 1) {
        const bool powered = s.vacuumSwitch && s.blade[0] && s.cut;
        if (!powered || s.lamp1 || c.time >= 16.0f) finish = true;
        if (s.gate && s.vacuum >= kRotaryEnd - 0.01f) {
            c.still += dt;
            if (c.still >= 2.5f) finish = true;
        }
    } else {
        const float goal = c.level == 1 ? 88.0f : (c.level == 2 ? 4.7f : 1.95f);
        if (s.helio != c.level || s.temp <= goal || s.lamp2 || c.time >= 18.0f) finish = true;
        if (!s.cooling) {
            c.still += dt;
            if (c.still >= 2.5f) finish = true;
        } else {
            c.still = 0.0f;
        }
    }
    if (finish) c.linger = 1.4f;
}

void StopMonitors() {
    for (Monitor& m : g_monitors) {
        if (m.node && m.shown) Screens::Hide(m.node);
        m = Monitor{};
    }
}

}

namespace anomaly::fase1 {

void Init() {
    Shutdown();
    g_sim = Sim{};
    g_later.clear();
    g_bound.clear();
    g_toast = Toast{};
    g_scene = SceneRun{};
    g_scale = 1.0f;
    g_wantVacuum = 0.0f;
    g_tempWatch = 0.0f;
    g_magnetHeat = 0.0f;
    g_seen.clear();
    g_place.clear();
    g_objTitle.clear();
    g_objText.clear();
    g_curTask = nullptr;
    g_curIndex = 0;
    g_hintStep = -1;
    g_hintLeft = 0.0f;
    g_clock = 0.0f;
    g_skip = 1.0f;
    g_skipStep = -1;
    BuildControls();
    BuildSteps();
    MakeMonitors();
    g_ready = true;
    Log::Info(L"[f1] fase 1 lista: " + std::to_wstring(g_controls.size()) + L" mandos");
}

void Update(float dt) {
    if (!g_ready) return;
    if (GameFlow::Paused()) return;
    g_clock += dt;
    g_seen.insert(Views::Current());
    g_active = !GameFlow::Paused() && GameFlow::Current() == GameFlow::Stage::Playing && !Views::Cinematic() &&
               !view_travel::Busy() && focusnav::FindBox(Views::Current()) != nullptr;

    for (size_t i = 0; i < g_later.size();) {
        if (g_clock >= g_later[i].at) {
            auto run = std::move(g_later[i].run);
            g_later.erase(g_later.begin() + static_cast<std::ptrdiff_t>(i));
            run();
        } else {
            ++i;
        }
    }

    const float sceneRate = g_scene.phase == 2 ? CinematicSkip::Rate() : 1.0f;
    UpdateScene(dt * sceneRate);
    if (g_skip > 1.0f) {
        if (g_skipStep >= 0) {
            if (CurrentStep() != g_skipStep) g_skip = 1.0f;
        } else if ((g_skipTime -= dt) <= 0.0f) {
            g_skip = 1.0f;
        }
    }
    const float sdt = dt * g_scale * g_skip * sceneRate;
    UpdateVacuum(sdt);
    UpdatePumps(sdt);
    UpdateCryo(sdt);
    UpdateFinale();
    UpdateLoops();
    for (auto& animate : g_animators) animate(dt);
    if (g_lamp) {
        g_lamp->materialPath = !g_sim.blade[2] ? L"Assets/Materials/mapa2/apagado.strmat" : g_sim.gate ? L"Assets/Materials/mapa2/led_rojo.strmat" : L"Assets/Materials/mapa2/led_verde.strmat";
    }
    DrawMonitors();
    UpdateGuide();
    DrawGuide(dt);
}

void Shutdown() {
    if (g_scene.phase == 2) Views::SetCinematic(false);
    g_scene = SceneRun{};
    g_scale = 1.0f;
    StopAllLoops();
    StopMonitors();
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
    g_steps.clear();
    g_later.clear();
    if (g_portal) g_portal->active = true;
    g_portal = nullptr;
    g_lamp = nullptr;
    g_curTask = nullptr;
    g_place.clear();
    g_objTitle.clear();
    g_objText.clear();
    SetMapButtonGlow(false);
    g_ready = false;
}

bool Done() { return g_sim.done; }
bool Mains() { return g_sim.blade[2]; }
bool Active() { return g_ready; }

float Temperature() { return g_sim.temp; }

bool CryoHolding() { return g_sim.done && Holding(); }

void SetMagnetHeat(float kelvin) { g_magnetHeat = std::max(0.0f, kelvin); }

void KickTemperature(float kelvin) { g_sim.temp = std::min(300.0f, g_sim.temp + kelvin); }

int PumpFlow(int pump) { return pump >= 0 && pump < 4 ? g_sim.flow[pump] : 0; }

bool PumpRunning(int pump) { return pump >= 0 && pump < 4 && Running(pump); }

bool PumpTripped(int pump) { return pump >= 0 && pump < 4 && g_sim.tripped[pump]; }

float PumpHeat(int pump) { return pump >= 0 && pump < 4 ? g_sim.heat[pump] : 0.0f; }

float PumpTripSeconds(int pump) { return std::max(0.0f, 1.0f - PumpHeat(pump)) / (0.05f * std::max(1.0f, g_scale * g_skip)); }

bool ValveOpen(int valve) { return valve >= 0 && valve < 3 && g_sim.valve[valve]; }

float TankLevel(int valve) { return valve >= 0 && valve < 3 ? g_sim.tank[valve] : 0.0f; }

bool LineClosed(int line) { return line >= 0 && line < 3 && g_sim.blade[line]; }

void OpenLine(int line) {
    if (line >= 0 && line < 3) SetBlade(line, false);
}

bool EmergencyOk() { return g_sim.cut && g_sim.cryo[0] && g_sim.cryo[1]; }

bool CutClosed() { return g_sim.cut; }

void CloseLine(int line) {
    if (line >= 0 && line < 3) SetBlade(line, true);
}

void FixEmergency() {
    SetCut(true);
    SetCryoValve(0, true);
    SetCryoValve(1, true);
}

void SetPumpFlow(int pump, int level) {
    if (pump >= 0 && pump < 4) SetFlow(pump, level);
}

void Hurry(float scale, float seconds) {
    g_skip = scale;
    g_skipStep = -1;
    g_skipTime = seconds;
}

void Settle() {
    Sim& s = g_sim;
    for (bool& blade : s.blade) blade = true;
    s.gate = false;
    s.cut = true;
    s.cryo[0] = true;
    s.cryo[1] = true;
    s.vacuumSwitch = true;
    for (int i = 0; i < 4; ++i) {
        s.pump[i] = true;
        s.tripped[i] = false;
        s.heat[i] = 0.0f;
        s.flow[i] = 3;
    }
    for (int i = 0; i < 3; ++i) {
        s.valve[i] = true;
        s.tank[i] = 1.0f;
    }
    s.helio = 3;
    s.vacuum = kVacuumTotal;
    s.temp = 1.9f;
    s.gradient = 0.0f;
    s.over = 0.0f;
    s.lock = 0.0f;
    s.stable = kStableSeconds;
    s.lamp1 = true;
    s.lamp2 = true;
    s.lamp3 = true;
    g_wantVacuum = 0.0f;
    g_tempWatch = 0.0f;
    g_skip = 1.0f;
    g_skipStep = -1;
    g_loops.rotaryOn = true;
    g_loops.rotaryAge = 100.0f;
    g_loops.turboOn = true;
    g_loops.turboAge = 100.0f;
}

bool SkipPhase() {
    if (!g_ready || g_sim.done) return false;
    if (g_scene.phase == 2) {
        EndScene();
    } else if (g_scene.phase == 1) {
        g_scene = SceneRun{};
        g_scale = 1.0f;
    }
    Settle();
    Log::Info(L"[f1] fase 1 saltada");
    return true;
}

bool SkipStep() {
    if (!g_ready || g_sim.done) return false;
    const int index = CurrentStep();
    if (index >= static_cast<int>(g_steps.size())) return false;
    Sim& s = g_sim;
    switch (index) {
    case 0: SetBlade(2, true); break;
    case 1: SetBlade(0, true); SetBlade(1, true); break;
    case 2: SetGate(false); break;
    case 3: SetVacuumSwitch(true); break;
    case 4:
        for (int i = 0; i < 4; ++i) SetPump(i, true);
        break;
    case 5:
        for (int i = 0; i < 4; ++i) SetFlow(i, 3);
        break;
    case 6:
        for (int i = 0; i < 3; ++i) SetValve(i, true);
        break;
    case 7:
    case 8:
    case 9: SetHelio(index - 6); break;
    default: break;
    }
    if (g_steps[static_cast<size_t>(index)].wait && !StepComplete(g_steps[static_cast<size_t>(index)])) {
        g_skip = 40.0f;
        g_skipStep = index;
    }
    Say("Skipped: " + g_steps[static_cast<size_t>(index)].title, true);
    (void)s;
    return true;
}

float LoadUnits() {
    int pumps = 0;
    for (int i = 0; i < 4; ++i) pumps += Running(i) ? 1 : 0;
    return static_cast<float>(BladesClosed()) + 0.5f * static_cast<float>(pumps) + (g_sim.vacuumSwitch ? 1.0f : 0.0f);
}

const std::string& GuidePlace() { return g_place; }

const std::string& ObjectiveTitle() { return g_objTitle; }

const std::string& ObjectiveText() { return g_objText; }

}

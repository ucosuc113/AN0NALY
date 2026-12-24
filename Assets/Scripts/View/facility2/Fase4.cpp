#include "Fase4.h"
#include "../../Services/CinematicBars.h"
#include "../../Services/CinematicSkip.h"
#include "../../Services/GameFlow.h"
#include "../../Services/MeshPoints.h"
#include "../../Services/Settings.h"
#include "../../Services/SfxFile.h"
#include "../../Services/TransformMath.h"
#include "../../Services/Views.h"
#include "Fase1.h"
#include "Fase2.h"
#include "FocusNav.h"
#include "Chip.h"
#include "Pantallas.h"
#include "finales/Finales.h"
#include "../../Services/GhostFrame.h"
#include "../../Services/HudOverlays.h"
#include "../../Services/SafeArea.h"
#include "../../Services/ViewTravel.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiDrawList.h"
#include "Engine/UI/UiService.h"
#include <cstdio>
#include "Engine/Audio/AudioService.h"
#include "Engine/Components/Rendering/SubViewport.h"
#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Rendering/MaterialCache.h"
#include "Engine/Rendering/MeshCache.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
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
using fase4::Running;

namespace {

struct Mark {
    float t;
    float v;
};

struct Shot {
    float beat;
    dx::XMFLOAT3 eye0;
    dx::XMFLOAT3 eye1;
    dx::XMFLOAT3 target0;
    dx::XMFLOAT3 target1;
    float fov0;
    float fov1;
    float roll0;
    float roll1;
};

struct Line {
    float beat;
    const char* text;
    bool ok;
};

struct Rig {
    GameObject* node;
    float intensity;
    dx::XMFLOAT3 pos;
    dx::XMFLOAT3 color;
    float range;
};

enum class Stage { Off, Film, Desk };

struct State {
    Stage stage = Stage::Off;
    float clock = 0.0f;
    float flow = 0.0f;
    float drift = 0.0f;
    float overheat = 0.0f;
    int alarm = 0;
    int event = 0;
    size_t line = 0;
    bool scheduled = false;
    VoiceId track = kInvalidVoice;
    VoiceId loop = kInvalidVoice;
    int64_t loopStart = 0;
    GameObject* beams[6]{};
    GameObject* blast = nullptr;
    GameObject* debris = nullptr;
    SubViewport* screen = nullptr;
    SubViewport saved;
};

State g_s;
fase4::Ride g_ride;
bool g_taken = false;

float Held(int beam)
{
    return g_taken ? g_ride.cut[beam] : 1.0f;
}

float Failing(int line)
{
    return g_taken ? g_ride.fail[line] : 0.0f;
}

float Alive()
{
    return 1.0f - 0.5f * (Failing(0) + Failing(1));
}

struct Prep {
    int wear[4]{};
    int off[2]{};
    int way[2]{1, 1};
    float seen[2][13]{};
    int rearmSeen = 0;
    bool permit = false;
    bool key = false;
    bool cover = false;
    float press = 0.0f;
    bool ready = false;
};

struct Check {
    bool ok;
    const char* tag;
    std::string hint;
    std::string box;
    std::string node;
};

Prep g_p;
std::vector<Check> g_checks;
std::string g_place;
std::vector<Rig> g_rigs;
std::vector<Rig> g_room;
GameObject* g_owner = nullptr;
GameObject* g_camera = nullptr;
float g_fov = 0.0f;
ColorGrading g_grade;
bool g_ready = false;

void Beep(bool fast) { sfxfile::Play(fast ? "beep_warn_rapido" : "beep_warn", -14.0f); }

float Clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

float Smooth(float u) {
    u = Clamp01(u);
    return u * u * (3.0f - 2.0f * u);
}

float Frac(float v) { return v - std::floor(v); }

float Unrest(float seed, float t) {
    return 0.5f + 0.25f * std::sin(t * 1.7f + seed * 12.9f) + 0.25f * std::sin(t * 4.3f + seed * 4.1f + std::sin(t * 0.9f + seed));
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

std::wstring ProjectFile(const wchar_t* relative) {
    std::wstring root = SceneService::ProjectRoot();
    if (!root.empty() && root.back() != L'/' && root.back() != L'\\') root += L'/';
    return root + relative;
}

constexpr float kBeat = 60.0f / 133.0f;
constexpr float kIgnite = 64.0f;
constexpr float kFull = 160.0f;
constexpr float kLaunch = 0.45f;
constexpr float kTrimFlight = 0.35f;
constexpr float kFilmBeats = 224.0f;
constexpr float kTrimAt[6] = {0.0f, 16.0f, 8.0f, 24.0f, 32.0f, 48.0f};

float Beat() { return g_s.clock / kBeat; }

bool Blackout(float b) { return (b >= 62.0f && b < kIgnite) || (b >= 158.0f && b < kFull); }

bool KickAt(int beat) {
    if (beat < 32 || beat == 127 || beat == 191) return false;
    return !(beat >= 60 && beat < 64) && !(beat >= 156 && beat < 160);
}

float Kick(float b) {
    const int beat = static_cast<int>(std::floor(b));
    if (Blackout(b) || !KickAt(beat)) return 0.0f;
    const bool muffled = beat < 64 || (beat >= 128 && beat < 160);
    return std::exp(-5.0f * (b - static_cast<float>(beat))) * (muffled ? 0.45f : 1.0f);
}

float Clap(float b) {
    const int bar = static_cast<int>(std::floor(b / 4.0f));
    const bool on = (bar >= 20 && bar < 31) || (bar >= 40 && bar != 55);
    const float since = b - 4.0f * static_cast<float>(bar) - 3.0f;
    if (!on || since < 0.0f || since > 0.62f) return 0.0f;
    return Settings::ReduceFlashing() ? 0.2f : 1.0f - 0.6f * since;
}

float Openness(float b) {
    static constexpr Mark kOpen[] = {{0.0f, 0.0f},    {32.0f, 0.10f},  {56.0f, 0.40f},  {61.9f, 0.70f}, {62.0f, 0.0f},
                                     {63.99f, 0.0f},  {64.0f, 1.0f},   {68.0f, 0.75f},  {72.0f, 0.24f},  {80.0f, 0.38f},  {104.0f, 0.72f}, {127.9f, 1.0f},
                                     {138.0f, 0.06f}, {146.0f, 0.06f}, {157.9f, 0.85f}, {158.0f, 0.0f}, {159.99f, 0.0f},
                                     {160.0f, 0.80f}, {192.0f, 0.92f}, {224.0f, 1.0f}};
    if (b >= kFilmBeats) {
        const float turn = Frac((b - kFilmBeats) / 32.0f);
        return 0.70f + 0.30f * (1.0f - std::fabs(2.0f * turn - 1.0f));
    }
    return Curve(kOpen, b);
}

float MainPower(float b) {
    if (g_taken)
    {
        return g_ride.power;
    }

    static constexpr Mark kPower[] = {{128.0f, 1.0f}, {138.0f, 0.30f}, {146.0f, 0.30f}, {157.9f, 0.85f}, {158.0f, 1.0f}};
    return Curve(kPower, b);
}

float Shock(float b) {
    float level = 0.0f;
    for (float at : kTrimAt) {
        if (b >= at) level = std::max(level, 0.45f * std::exp(-0.55f * (b - at)));
    }
    if (Blackout(b)) return 0.0f;
    return level * (Settings::ReduceFlashing() ? 0.4f : 1.0f);
}

float SinceBlast(float b, float at) { return (b - at) * kBeat; }

bool Frozen(float b) {
    const float since = SinceBlast(b, kIgnite);
    return since >= 0.0f && since < 0.21f && !Settings::ReduceFlashing();
}

float LensTime(float b) {
    const bool calm = Settings::ReduceFlashing();
    if (b >= kFull - 1.0f) {
        const float since = SinceBlast(b, kFull);
        return since < 6.0f ? 1000.0f + since : 99.0f;
    }
    const float since = SinceBlast(b, kIgnite);
    if (since < -1.0f || since > 6.0f) return 99.0f;
    return calm ? 1000.0f + since : since;
}

float Launch(float b, float at) { return Clamp01((b - at + kLaunch) / kLaunch); }

float MouthCharge(float b) {
    if (b < 32.0f) return 0.0f;
    if (b < 62.0f) return 0.40f * Smooth((b - 32.0f) / 28.0f) * (0.85f + 0.3f * Frac(-b));
    const float at = b < 158.0f ? kIgnite : kFull;
    const float left = at - b;
    if (left > 0.0f && left <= 2.0f) {
        const float u = Clamp01((2.0f - left) / (2.0f - kLaunch));
        const float swell = 0.30f + 0.95f * u * u;
        return left > kLaunch ? swell : 1.7f - 0.8f * Launch(b, at);
    }
    return b >= kIgnite && b < 158.0f ? 0.9f * std::exp(-1.2f * (b - kIgnite)) : 0.9f * std::exp(-1.2f * std::max(0.0f, b - kFull));
}

float FlowRate(float b) {
    const float since = SinceBlast(b, kIgnite);
    if (since < 0.0f || since > 1.6f) return Blackout(b) ? 1.8f : 1.0f;
    if (since < 0.21f) return 0.05f;
    return 0.25f + 0.75f * Smooth((since - 0.21f) / 1.2f);
}

float Flash() {
    if (g_taken)
    {
        return g_ride.since < 0.0f ? 0.0f : std::exp(-1.6f * g_ride.since) * (Settings::ReduceFlashing() ? 0.25f : 1.0f);
    }

    const float b = Beat();
    float level = 0.0f;
    for (float at : {kIgnite, kFull}) {
        if (b >= at && !Frozen(b)) level = std::max(level, std::exp(-0.9f * (b - at)));
    }
    return Blackout(b) ? 0.0f : level * (Settings::ReduceFlashing() ? 0.25f : 1.0f);
}

float TrimPower(int i, float b) {
    if (b < kTrimAt[i] || Blackout(b)) return 0.0f;
    const float held = Held(i < 4 ? 2 + i : 1);
    const float since = b - kTrimAt[i];
    float hold = 0.42f;
    if (b >= kIgnite) {
        const int turn = static_cast<int>(std::floor(b)) + (i < 4 ? i / 2 : 0);
        const float pulse = i < 4 ? (turn % 2 == 0 ? std::exp(-2.2f * Frac(b)) : 0.0f) : std::exp(-3.0f * Frac(b + 0.5f));
        hold = 0.45f + 0.55f * pulse;
    }
    const float carry = b >= 128.0f && b < 158.0f ? Smooth((b - 128.0f) / 8.0f) : 0.0f;
    return held * (std::max(hold, carry) + 0.9f * std::exp(-0.8f * since));
}

float CrossX() { return 10.4f * g_s.drift; }

constexpr const wchar_t* kBeamMaterial = L"Assets/Materials/Orb.strmat";
constexpr float kMouth = 12.7f;
constexpr float kPlateau = 7.3f;
constexpr float kTrimLength = 30.1f;
constexpr const wchar_t* kStartPath = L"Assets/Audio/Instalacion2/Fase4/iniciado.ogg";
constexpr const wchar_t* kHoldPath = L"Assets/Audio/Instalacion2/Fase4/reactor.ogg";
constexpr float kStartDb = -7.0f;
constexpr float kHoldDb = -13.0f;
constexpr float kBehind = 60.0f;
constexpr const wchar_t* kDebrisMesh = L"runtime/reactor_debris";
constexpr const wchar_t* kBlastMesh = L"runtime/reactor_blast";
constexpr const wchar_t* kBeamMesh[3] = {L"runtime/reactor_main", L"runtime/reactor_vertical", L"runtime/reactor_trim"};
constexpr float kBeamScale[3] = {1.0f, 0.52f, 0.34f};
constexpr dx::XMFLOAT3 kCentre{0.0f, kAxisY, 26.0f};

constexpr Shot Cam(float beat, dx::XMFLOAT3 eye0, dx::XMFLOAT3 eye1, dx::XMFLOAT3 to0, dx::XMFLOAT3 to1, float fov0, float fov1,
                   float roll0, float roll1) {
    return Shot{beat, eye0, eye1, to0, to1, fov0, fov1, roll0, roll1};
}

constexpr Shot kShots[] = {
    Cam(0.0f, {-24.0f, 6.4f, 28.0f}, {-20.0f, 4.6f, 24.0f}, {-26.5f, 3.4f, 36.0f}, {-12.0f, -0.8f, 30.5f}, 58.0f, 62.0f, -10.0f, -4.0f),
    Cam(8.0f, {24.0f, 6.4f, 28.0f}, {20.0f, 4.6f, 24.0f}, {26.5f, 3.4f, 36.0f}, {12.0f, -0.8f, 30.5f}, 58.0f, 62.0f, 10.0f, 4.0f),
    Cam(16.0f, {-16.0f, -7.0f, 8.0f}, {-10.0f, -8.0f, 9.0f}, {-16.0f, 0.5f, 19.0f}, {-3.0f, -3.5f, 25.0f}, 64.0f, 58.0f, -8.0f, 0.0f),
    Cam(24.0f, {0.0f, 9.0f, 1.0f}, {0.0f, 6.0f, 6.0f}, {6.0f, -2.0f, 24.0f}, {0.0f, -4.5f, 26.0f}, 76.0f, 64.0f, 6.0f, 0.0f),
    Cam(32.0f, {5.5f, -14.0f, 15.0f}, {3.5f, -11.5f, 15.5f}, {0.0f, -12.5f, 26.0f}, {0.0f, -6.5f, 26.0f}, 58.0f, 54.0f, 8.0f, 0.0f),
    Cam(48.0f, {-6.5f, 5.5f, 14.0f}, {-4.0f, 1.5f, 15.0f}, {0.0f, 3.5f, 26.0f}, {0.0f, -3.0f, 26.0f}, 58.0f, 54.0f, -8.0f, 0.0f),
    Cam(56.0f, {0.0f, -4.5f, 6.0f}, {0.0f, -4.5f, 12.0f}, kCentre, kCentre, 58.0f, 46.0f, 0.0f, 0.0f),
    Cam(62.0f, {0.0f, -3.6f, 7.5f}, {0.0f, -4.0f, 8.6f}, kCentre, kCentre, 66.0f, 60.0f, 0.0f, 0.0f),
    Cam(64.0f, {0.0f, -4.0f, 8.6f}, {0.0f, -3.4f, 5.6f}, kCentre, kCentre, 50.0f, 68.0f, 0.0f, 0.0f),
    Cam(66.0f, {-7.5f, -7.5f, 13.0f}, {-6.0f, -8.5f, 12.0f}, {0.5f, -4.0f, 26.0f}, kCentre, 70.0f, 64.0f, -19.0f, -12.0f),
    Cam(68.0f, {11.0f, 1.5f, 10.0f}, {17.0f, 6.5f, 5.5f}, {-0.5f, -4.4f, 26.0f}, {-0.5f, -4.4f, 26.0f}, 62.0f, 68.0f, 15.0f, 5.0f),
    Cam(72.0f, {9.0f, 1.0f, 6.5f}, {7.0f, 0.0f, 8.5f}, {-1.0f, -4.6f, 26.0f}, {-1.6f, -4.6f, 26.0f}, 70.0f, 62.0f, -16.0f, -11.0f),
    Cam(88.0f, {-15.0f, 1.6f, 14.0f}, {-11.0f, 0.2f, 14.5f}, {3.0f, -5.0f, 26.5f}, {3.5f, -4.8f, 26.0f}, 62.0f, 56.0f, -9.0f, -4.0f),
    Cam(96.0f, {4.5f, -11.0f, 16.0f}, {1.5f, -9.5f, 16.5f}, {0.0f, -3.6f, 26.0f}, {0.0f, -4.0f, 26.0f}, 64.0f, 58.0f, 13.0f, 6.0f),
    Cam(112.0f, {-19.0f, 9.5f, 7.0f}, {-13.0f, 7.0f, 6.0f}, {1.0f, -5.0f, 27.0f}, {1.0f, -4.5f, 26.0f}, 62.0f, 60.0f, 9.0f, 3.0f),
    Cam(128.0f, {6.5f, -3.0f, 15.0f}, {2.5f, -3.6f, 14.0f}, {0.0f, -4.2f, 26.0f}, kCentre, 58.0f, 54.0f, 5.0f, 0.0f),
    Cam(144.0f, {-9.0f, -8.0f, 12.0f}, {0.0f, -4.5f, 12.5f}, {0.0f, -4.0f, 26.0f}, kCentre, 60.0f, 50.0f, -7.0f, 0.0f),
    Cam(158.0f, {0.0f, -3.6f, 6.5f}, {0.0f, -3.8f, 7.6f}, kCentre, kCentre, 70.0f, 64.0f, 0.0f, 0.0f),
    Cam(160.0f, {0.0f, -3.8f, 7.6f}, {0.0f, -0.5f, 1.8f}, kCentre, kCentre, 64.0f, 76.0f, 0.0f, 0.0f),
    Cam(168.0f, {16.0f, 1.6f, 13.0f}, {12.0f, 0.4f, 14.0f}, {-3.0f, -5.0f, 26.5f}, {-3.6f, -4.8f, 26.0f}, 62.0f, 56.0f, 10.0f, 4.0f),
    Cam(176.0f, {-9.0f, 1.0f, 6.5f}, {-7.0f, 0.0f, 8.5f}, {1.0f, -4.6f, 26.0f}, {1.6f, -4.6f, 26.0f}, 70.0f, 62.0f, 16.0f, 11.0f),
    Cam(184.0f, {-3.5f, 5.5f, 15.0f}, {-1.0f, 3.5f, 15.5f}, {0.0f, -4.0f, 26.0f}, {0.0f, -4.4f, 26.0f}, 64.0f, 58.0f, -12.0f, -5.0f),
    Cam(192.0f, {5.0f, -9.0f, 17.0f}, {-5.0f, -8.0f, 17.0f}, {0.0f, -4.0f, 26.0f}, {0.0f, -4.0f, 26.0f}, 62.0f, 62.0f, 12.0f, -12.0f),
    Cam(200.0f, {20.0f, 10.0f, 7.0f}, {15.0f, 7.0f, 6.0f}, {-1.0f, -5.0f, 27.0f}, {-1.0f, -4.5f, 26.0f}, 62.0f, 60.0f, -9.0f, -3.0f),
    Cam(208.0f, {0.0f, -4.5f, 15.0f}, {0.0f, -1.0f, 3.0f}, kCentre, kCentre, 58.0f, 74.0f, 9.0f, 0.0f),
    Cam(216.0f, {0.0f, -1.0f, 3.0f}, {0.0f, 0.2f, -3.0f}, kCentre, kCentre, 66.0f, 54.0f, 0.0f, 0.0f),
};

constexpr Line kLines[] = {
    {0.0f, "TRIM INJECTOR 1 ON AXIS", false},
    {8.0f, "TRIM INJECTOR 4 ON AXIS", false},
    {16.0f, "TRIM INJECTOR 2 ON AXIS", false},
    {24.0f, "TRIM INJECTOR 5 ON AXIS", false},
    {32.0f, "LOWER VERTICAL CLOSES THE TRAP", false},
    {48.0f, "UPPER VERTICAL CLOSES THE TRAP", false},
    {56.0f, "MAIN EMITTERS AT FULL CHARGE", false},
    {62.0f, "", false},
    {64.0f, "COLLISION AT CENTRE", true},
    {88.0f, "LUMINOSITY RISING", false},
    {128.0f, "MAIN EMITTERS THROTTLED", false},
    {137.0f, "TRIM INJECTORS HOLD THE CROSSING", false},
    {158.0f, "", false},
    {160.0f, "FULL POWER", true},
    {208.0f, "CROSSING HELD AT CENTRE", true},
};

struct Jolt {
    float beat;
    float amount;
    float seconds;
};

constexpr Jolt kJolts[] = {{0.0f, 0.03f, 1.6f},  {8.0f, 0.03f, 1.6f},  {16.0f, 0.03f, 1.6f},  {24.0f, 0.035f, 1.6f}, {32.0f, 0.045f, 2.0f},
                           {48.0f, 0.045f, 2.0f}, {64.0f, 0.17f, 3.2f}, {128.0f, 0.03f, 2.0f}, {160.0f, 0.11f, 2.8f}, {192.0f, 0.05f, 2.0f}};

MeshData BuildDebris() {
    MeshData mesh;
    mesh.name = "reactor_debris";
    std::mt19937 rng(1957u);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const auto span = [&](float lo, float hi) { return lo + (hi - lo) * unit(rng); };
    const auto tube = [&mesh](const std::vector<dx::XMFLOAT3>& path, float id, float thick, bool taper) {
        const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        const size_t count = path.size();
        for (size_t i = 0; i < count; ++i) {
            const dx::XMVECTOR here = dx::XMLoadFloat3(&path[i]);
            const dx::XMVECTOR ahead = dx::XMLoadFloat3(&path[std::min(i + 1, count - 1)]);
            const dx::XMVECTOR behind = dx::XMLoadFloat3(&path[i > 0 ? i - 1 : 0]);
            const dx::XMVECTOR dir = dx::XMVector3Normalize(dx::XMVectorSubtract(ahead, behind));
            const dx::XMVECTOR pole = std::fabs(dx::XMVectorGetY(dir)) > 0.9f ? dx::XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f)
                                                                           : dx::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
            const dx::XMVECTOR side = dx::XMVector3Normalize(dx::XMVector3Cross(dir, pole));
            const dx::XMVECTOR up = dx::XMVector3Cross(side, dir);
            const float s = static_cast<float>(i) / static_cast<float>(count - 1);
            const float r = taper ? thick * (1.0f - s) + 0.01f : thick;
            for (int k = 0; k < 3; ++k) {
                const float a = dx::XM_2PI * static_cast<float>(k) / 3.0f;
                const dx::XMVECTOR n = dx::XMVectorAdd(dx::XMVectorScale(side, std::cos(a)), dx::XMVectorScale(up, std::sin(a)));
                MeshVertex v{};
                dx::XMStoreFloat3(&v.position, dx::XMVectorAdd(here, dx::XMVectorScale(n, r)));
                dx::XMStoreFloat3(&v.normal, n);
                v.uv = {s, id};
                mesh.vertices.push_back(v);
            }
        }
        for (uint32_t i = 0; i + 1 < count; ++i) {
            for (uint32_t k = 0; k < 3; ++k) {
                const uint32_t a = base + i * 3 + k;
                const uint32_t b = base + i * 3 + (k + 1) % 3;
                for (uint32_t v : {a, b, a + 3, b, b + 3, a + 3}) mesh.indices.push_back(v);
            }
        }
    };
    const auto ball = [&] {
        const float y = span(-1.0f, 1.0f);
        const float a = span(0.0f, dx::XM_2PI);
        const float r = std::sqrt(1.0f - y * y);
        return dx::XMFLOAT3{r * std::cos(a), y, r * std::sin(a)};
    };

    for (int id = 0; id < 96; ++id) {
        const bool stiff = id % 5 < 2;
        const bool grand = id % 10 == 4;
        dx::XMFLOAT3 field{span(0.2f, 1.0f), span(-0.8f, 0.8f), span(0.2f, 1.2f) * (id % 2 ? 1.0f : -1.0f)};
        const dx::XMVECTOR b = dx::XMVector3Normalize(dx::XMLoadFloat3(&field));
        const dx::XMFLOAT3 aim = ball();
        dx::XMVECTOR e1 = dx::XMLoadFloat3(&aim);
        e1 = dx::XMVector3Normalize(dx::XMVectorSubtract(e1, dx::XMVectorScale(b, dx::XMVectorGetX(dx::XMVector3Dot(e1, b)))));
        const dx::XMVECTOR e2 = dx::XMVector3Cross(b, e1);
        const float radius = stiff ? span(14.0f, 40.0f) : (grand ? span(5.0f, 8.0f) : span(0.5f, 3.4f) * span(0.6f, 1.0f));
        const float turns = stiff ? span(0.05f, 0.12f) : (grand ? span(1.6f, 2.8f) : span(0.8f, 4.2f));
        const float drift = stiff ? span(-9.0f, 9.0f) : span(-7.0f, 7.0f);
        const float loss = stiff ? 0.1f : (grand ? span(1.4f, 2.1f) : span(0.6f, 2.4f));
        const float charge = unit(rng) < 0.5f ? -1.0f : 1.0f;
        const int strands = stiff ? 1 : 1 + static_cast<int>(span(0.0f, 2.99f));
        const int steps = stiff ? 14 : 84;
        const dx::XMFLOAT3 away = ball();
        const float far = stiff || id % 3 ? 0.0f : span(1.5f, 4.5f);
        const dx::XMFLOAT3 born{away.x * far, away.y * far, away.z * far};
        for (int strand = 0; strand < strands; ++strand) {
            const float wide = radius * (1.0f + 0.07f * static_cast<float>(strand));
            std::vector<dx::XMFLOAT3> path;
            dx::XMVECTOR at = dx::XMVectorScale(dx::XMLoadFloat3(&born), 1.0f);
            const float turn = charge * dx::XM_2PI * turns / static_cast<float>(steps);
            for (int i = 0; i <= steps; ++i) {
                dx::XMFLOAT3 point;
                dx::XMStoreFloat3(&point, at);
                path.push_back(point);
                const float s = static_cast<float>(i) / static_cast<float>(steps);
                const float angle = turn * static_cast<float>(i);
                const float arc = wide * std::exp(-loss * s) * std::fabs(turn);
                at = dx::XMVectorAdd(at, dx::XMVectorScale(e1, std::cos(angle) * arc));
                at = dx::XMVectorAdd(at, dx::XMVectorScale(e2, std::sin(angle) * arc));
                at = dx::XMVectorAdd(at, dx::XMVectorScale(b, drift / static_cast<float>(steps)));
            }
            tube(path, static_cast<float>(id), stiff ? 0.045f : (grand ? 0.075f : 0.055f), false);
        }
    }
    for (int id = 0; id < 110; ++id) {
        const dx::XMFLOAT3 aim = ball();
        const float length = span(2.4f, 4.6f) + (id % 6 == 0 ? span(1.5f, 4.0f) : 0.0f);
        tube({{aim.x * 0.02f, aim.y * 0.02f, aim.z * 0.02f}, {aim.x * length, aim.y * length, aim.z * length}},
             static_cast<float>(1000 + id), span(0.16f, 0.42f), true);
    }
    for (int id = 0; id < 34; ++id) {
        const dx::XMFLOAT3 aim = ball();
        const float length = span(7.0f, 12.5f);
        const float fork = span(0.45f, 0.95f);
        std::vector<dx::XMFLOAT3> path;
        const int steps = 16;
        for (int i = 0; i <= steps; ++i) {
            const float s = static_cast<float>(i) / static_cast<float>(steps);
            const float loose = i == 0 ? 0.0f : fork * (0.4f + s);
            path.push_back({aim.x * length * s + span(-loose, loose), aim.y * length * s + span(-loose, loose),
                            aim.z * length * s + span(-loose, loose)});
        }
        tube(path, static_cast<float>(2000 + id), span(0.05f, 0.11f), false);
    }
    for (int id = 0; id < 46; ++id) {
        const dx::XMFLOAT3 aim = ball();
        const float length = span(6.5f, 13.0f);
        tube({{aim.x * 0.1f, aim.y * 0.1f, aim.z * 0.1f},
              {aim.x * length * 0.5f, aim.y * length * 0.5f, aim.z * length * 0.5f},
              {aim.x * length, aim.y * length, aim.z * length}},
             static_cast<float>(3000 + id), span(0.30f, 0.75f), true);
    }
    for (int id = 0; id < 190; ++id) {
        const dx::XMFLOAT3 aim = ball();
        const float speed = span(5.0f, 15.0f);
        std::vector<dx::XMFLOAT3> path;
        const int steps = 26;
        for (int i = 0; i <= steps; ++i) {
            const float t = 2.4f * static_cast<float>(i) / static_cast<float>(steps);
            const float drag = (1.0f - std::exp(-1.1f * t)) / 1.1f;
            path.push_back({aim.x * speed * drag, (aim.y * speed + 1.5f) * drag - 2.4f * t * t, aim.z * speed * drag});
        }
        tube(path, static_cast<float>(4000 + id), span(0.045f, 0.09f), false);
    }
    SubMesh all;
    all.materialName = "debris";
    all.indexCount = static_cast<uint32_t>(mesh.indices.size());
    mesh.submeshes.push_back(all);
    ComputeMeshBounds(mesh);
    return mesh;
}

MeshData BuildBeamBox(float from, float to, float wide) {
    MeshData mesh;
    mesh.name = "reactor_beam";
    const float half[3] = {0.5f * (to - from), wide, wide};
    for (int axis = 0; axis < 3; ++axis) {
        for (float way : {-1.0f, 1.0f}) {
            const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
            for (int k = 0; k < 4; ++k) {
                float at[3]{};
                float normal[3]{};
                at[axis] = way * half[axis];
                normal[axis] = way;
                at[(axis + 1) % 3] = (k == 1 || k == 2 ? 1.0f : -1.0f) * half[(axis + 1) % 3];
                at[(axis + 2) % 3] = (k >= 2 ? 1.0f : -1.0f) * half[(axis + 2) % 3];
                MeshVertex v{};
                v.position = {at[0] + 0.5f * (from + to), at[1], at[2] - kBehind};
                v.normal = {normal[0], normal[1], normal[2]};
                mesh.vertices.push_back(v);
            }
            for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(base + i);
        }
    }
    SubMesh all;
    all.materialName = "beam";
    all.indexCount = static_cast<uint32_t>(mesh.indices.size());
    mesh.submeshes.push_back(all);
    ComputeMeshBounds(mesh);
    return mesh;
}

GameObject* Spawn(const char* name) {
    auto node = std::make_unique<GameObject>();
    node->name = name;
    node->materialPath = kBeamMaterial;
    node->castShadows = false;
    node->active = false;
    auto& roots = SceneService::MutableRoots();
    roots.push_back(std::move(node));
    return roots.back().get();
}

void Build() {
    if (g_s.beams[0]) return;
    MeshCache* meshes = SceneService::Meshes();
    if (!meshes) return;
    meshes->Upload(kDebrisMesh, BuildDebris());
    meshes->Upload(kBeamMesh[0], BuildBeamBox(-kMouth, kMouth, 3.7f));
    meshes->Upload(kBeamMesh[1], BuildBeamBox(-kPlateau, kPlateau, 3.6f * kBeamScale[1]));
    meshes->Upload(kBeamMesh[2], BuildBeamBox(-kTrimLength, 0.0f, 3.6f * kBeamScale[2]));
    meshes->Upload(kBlastMesh, BuildBeamBox(-16.0f, 16.0f, 16.0f));
    const auto own = [](GameObject* node) {
        node->faceCulling = false;
        if (Material* m = SceneService::UniqueMaterial(*node)) {
            m->albedoColor = {1.0f, 1.0f, 1.0f, 0.99f};
            m->surface = Material::Surface::Transparent;
            m->blend = Material::Blend::Alpha;
        }
    };
    const char* const names[6] = {"ReactorHaz", "ReactorVertical", "ReactorIny1", "ReactorIny2", "ReactorIny4", "ReactorIny5"};
    for (int i = 0; i < 6; ++i) {
        GameObject* node = Spawn(names[i]);
        g_s.beams[i] = node;
        node->meshPath = kBeamMesh[i < 2 ? i : 2];
        dx::XMVECTOR x = dx::XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
        if (i == 1) x = dx::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
        if (i >= 2) x = dx::XMVector3Normalize(dx::XMVectorSubtract(dx::XMLoadFloat3(&kCentre), dx::XMLoadFloat3(&kMuzzle[i - 2])));
        dx::XMVECTOR z = dx::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
        z = dx::XMVector3Normalize(dx::XMVectorSubtract(z, dx::XMVectorScale(x, dx::XMVectorGetX(dx::XMVector3Dot(z, x)))));
        dx::XMMATRIX basis = dx::XMMatrixIdentity();
        basis.r[0] = x;
        basis.r[1] = dx::XMVector3Cross(z, x);
        basis.r[2] = z;
        const dx::XMFLOAT3 turn = EulerDegreesOf(basis);
        dx::XMFLOAT3 at;
        dx::XMStoreFloat3(&at, dx::XMVectorAdd(dx::XMLoadFloat3(&kCentre), dx::XMVectorScale(z, kBehind)));
        node->transform.position[0] = at.x;
        node->transform.position[1] = at.y;
        node->transform.position[2] = at.z;
        node->transform.rotation[0] = turn.x;
        node->transform.rotation[1] = turn.y;
        node->transform.rotation[2] = turn.z;
        own(node);
    }
    g_s.blast = Spawn("ReactorChoque");
    g_s.blast->meshPath = kBlastMesh;
    g_s.blast->transform.position[1] = kAxisY;
    g_s.blast->transform.position[2] = 26.0f + kBehind;
    own(g_s.blast);
    g_s.debris = Spawn("ReactorTrazas");
    g_s.debris->meshPath = kDebrisMesh;
    own(g_s.debris);

    if (GameObject* screen = FindByPath(SceneService::MutableRoots(), "PixelViewport")) {
        for (const auto& part : screen->components) {
            if (part && part->type == ComponentType::SubViewport) g_s.screen = static_cast<SubViewport*>(part.get());
        }
        if (g_s.screen) g_s.saved = *g_s.screen;
    }
}

Material* LensMaterial() {
    MaterialCache* materials = SceneService::Materials();
    return materials ? materials->GetMutable(kBeamMaterial) : nullptr;
}

void ClearLens() {
    if (Material* lens = LensMaterial()) {
        for (int row : {4, 5, 7}) lens->userParams[row] = {0.0f, 0.0f, 0.0f, 0.0f};
    }
}

void UpdateLights() {
    const float b = Beat();
    const bool dark = Blackout(b) || Frozen(b);
    const float open = Openness(b);
    const float kick = Kick(b);
    const float clap = Clap(b);
    const float flash = Flash();
    const float shock = Shock(b);
    const float live = Settings::ReduceFlashing() ? 1.0f : 0.86f + 0.28f * Unrest(3.0f, g_s.clock * 9.0f);
    int core = 0;
    int front = 0;
    for (const Rig& rig : g_rigs) {
        if (!rig.node->light) continue;
        rig.node->active = true;
        const auto put = [&](const dx::XMFLOAT3& at, const dx::XMFLOAT3& color, float power, float range) {
            rig.node->transform.position[0] = at.x;
            rig.node->transform.position[1] = at.y;
            rig.node->transform.position[2] = at.z;
            rig.node->light->color = color;
            rig.node->light->intensity = power;
            rig.node->light->range = range;
        };
        if (rig.node->name.rfind("Acel_Nucleo", 0) == 0) {
            if (core++ == 0) {
                const float knot = b < kIgnite ? 0.25f + 0.02f * b + 2.2f * shock : Held(0) * Alive() * (1.2f + 3.8f * MainPower(b) * (0.6f + 0.6f * kick)) + 9.0f * flash;
                put({CrossX(), kAxisY + 2.4f, 22.5f}, {1.0f, 0.40f, 0.16f}, dark ? 0.0f : knot * live, 40.0f);
            } else if (b < kIgnite) {
                int last = 0;
                for (int i = 0; i < 6; ++i) {
                    if (b >= kTrimAt[i] && kTrimAt[i] >= kTrimAt[last]) last = i;
                }
                const dx::XMFLOAT3 at = kMuzzle[last];
                put({at.x * 0.86f, at.y * (last >= 4 ? 0.7f : 0.86f), last >= 4 ? 21.0f : at.z - 4.0f},
                    last >= 4 ? dx::XMFLOAT3{0.35f, 0.9f, 1.0f} : (last < 2 ? dx::XMFLOAT3{0.9f, 0.3f, 1.0f} : dx::XMFLOAT3{1.0f, 0.55f, 0.2f}),
                    dark ? 0.0f : 0.6f + 7.0f * shock, 32.0f);
            } else {
                put({kMouth - 2.0f, kAxisY + 2.6f, 22.5f}, {1.0f, 0.16f, 0.30f}, dark ? 0.0f : 3.0f * live * MainPower(b) * Held(0) * Alive(), 30.0f);
            }
        } else if (front++ == 0) {
            put({-17.0f, 6.0f, 13.0f}, {0.80f, 0.45f, 1.0f}, dark ? 0.55f * MouthCharge(b) : 0.12f + 1.2f * open + 0.5f * kick, 65.0f);
        } else {
            put({17.0f, 6.0f, 13.0f}, {1.0f, 0.62f, 0.48f}, dark ? 0.55f * MouthCharge(b) : 0.12f + 1.2f * open + 0.5f * kick, 65.0f);
        }
    }
    for (const Rig& rig : g_room) {
        const bool low = rig.node->name.rfind("Camara_Abajo", 0) == 0;
        rig.node->active = !dark;
        rig.node->light->color = low ? dx::XMFLOAT3{1.0f, 0.10f + 0.25f * open, 0.08f + 0.45f * open} : dx::XMFLOAT3{0.85f, 0.92f, 1.0f};
        rig.node->light->intensity = rig.intensity * (low ? 0.10f + 0.5f * open + 0.9f * kick : 0.04f + 0.45f * open + 1.3f * clap);
    }
}

void UpdateBeams() {
    const float b = Beat();
    const float t = g_s.flow;
    const float calm = Settings::ReduceFlashing() ? 0.2f : 1.0f;
    const bool dark = Blackout(b);
    const float open = Openness(b);
    const float kick = Kick(b);
    const float power = MainPower(b);
    const float reach = b < kIgnite ? Launch(b, kIgnite) : (dark ? Launch(b, kFull) : 1.0f);
    const float struck = g_taken ? g_ride.since : SinceBlast(b, kIgnite);
    const float held = Held(0);
    int lit = 0;
    for (float at : kTrimAt) lit += b >= at ? 1 : 0;
    float burst = b < kIgnite ? 0.07f * static_cast<float>(lit) + 0.25f * Shock(b)
                              : (0.42f + 0.50f * power) * (0.86f + 0.34f * kick) + 0.55f * Flash() + (struck >= 0.0f ? 1.1f * std::exp(-1.1f * struck) : 0.0f);
    if (dark) burst = 0.0f;

    if (g_taken)
    {
        burst *= g_ride.core * Alive();
    }

    for (int i = 0; i < 6; ++i) {
        GameObject* node = g_s.beams[i];
        if (!node) continue;
        Material* m = SceneService::UniqueMaterial(*node);
        if (!m) continue;
        const float scale = kBeamScale[i < 2 ? i : 2];
        if (i == 0) {
            node->active = (held > 0.01f && Alive() > 0.0f) || burst > 0.02f;
            m->userParams[6] = {Failing(0), Failing(1), 0.0f, 0.0f};
            m->userParams[0] = {reach, reach, CrossX(), 1.0f};
            m->userParams[1] = {2.0f, 1.75f * held * (g_taken ? g_ride.wide : 1.0f), kBehind, 1.0f};
            m->userParams[2] = {-kMouth, kMouth, t, burst};
            m->userParams[3] = {calm, MouthCharge(b), std::max(0.02f, power) * (0.94f + 0.26f * kick), dark ? 0.6f : 0.15f + 0.85f * open};
            continue;
        }
        const int first = i == 1 ? 4 : i - 2;
        const float now = i == 1 ? std::max(TrimPower(4, b), TrimPower(5, b)) : TrimPower(first, b);
        const float a = Clamp01((b - kTrimAt[first]) / kTrimFlight);
        const float top = i == 1 ? Clamp01((b - kTrimAt[5]) / kTrimFlight) : 0.0f;
        const float low = i == 1 ? Failing(2) : Failing(i + 2);
        const float high = i == 1 ? Failing(3) : low;
        node->active = now > 0.01f && std::min(low, high) < 0.999f;
        m->userParams[6] = {low, high, 0.0f, 0.0f};
        const float end = i == 1 ? kPlateau : kTrimLength;
        m->userParams[0] = {a, top, 0.0f, 1.0f};
        m->userParams[1] = {i == 1 ? 2.1f : (i < 4 ? 2.2f : 2.3f), 1.75f, kBehind, scale};
        m->userParams[2] = {-end / scale, i == 1 ? end / scale : 0.05f, 1.5f * t, 0.0f};
        m->userParams[3] = {calm, 0.0f, std::min(1.35f, 0.35f + 0.65f * now), 0.35f + 0.65f * open};
    }
    if (g_s.debris) {
        g_s.debris->active = !dark && burst > 0.02f;
        g_s.debris->transform.position[0] = CrossX();
        g_s.debris->transform.position[1] = kAxisY;
        g_s.debris->transform.position[2] = 26.0f;
        const float size = b < kIgnite ? 0.30f + 0.035f * static_cast<float>(lit) : 0.80f + 0.20f * power;
        for (float& s : g_s.debris->transform.scale) s = size;
        if (Material* m = SceneService::UniqueMaterial(*g_s.debris)) {
            m->userParams[0] = {struck >= 0.0f && struck < 5.0f ? struck : -1.0f, 0.0f, 0.0f, 1.0f};
            m->userParams[1] = {3.0f, 0.0f, 0.0f, 1.0f};
            m->userParams[2] = {0.0f, 0.0f, t, b < kIgnite ? 0.25f + 1.2f * Shock(b) : burst};
            m->userParams[3] = {calm, 0.0f, b < kIgnite ? 0.35f : 0.35f + 0.65f * open, 1.0f};
        }
    }
    if (g_s.blast) {
        g_s.blast->active = struck >= 0.0f && struck < 4.5f;
        g_s.blast->transform.position[0] = CrossX();
        if (Material* m = SceneService::UniqueMaterial(*g_s.blast)) {
            m->userParams[0] = {struck, 0.0f, 0.0f, 1.0f - Smooth((struck - 3.0f) / 1.5f)};
            m->userParams[1] = {4.0f, 0.0f, kBehind, 1.0f};
        }
    }
    if (g_s.screen) {
        g_s.screen->bloom = true;
        g_s.screen->bloomThreshold = 0.80f;
        g_s.screen->bloomRadius = 1.4f;
        g_s.screen->bloomIntensity = 0.38f + 0.22f * kick + 0.8f * Flash() + 0.4f * Shock(b);
    }
}

void UpdateCamera() {
    if (g_s.stage != Stage::Film) return;
    const float b = Beat();
    size_t now = 0;
    const size_t count = sizeof(kShots) / sizeof(kShots[0]);
    while (now + 1 < count && b >= kShots[now + 1].beat) ++now;
    const Shot& shot = kShots[now];
    const float next = now + 1 < count ? kShots[now + 1].beat : kFilmBeats;
    const float u = Clamp01((b - shot.beat) / (next - shot.beat));
    float k = 0.5f * (u + Smooth(u));
    if (shot.beat == kIgnite || shot.beat == kFull) k = 1.0f - std::pow(1.0f - u, 4.0f);
    const auto mix = [k](const dx::XMFLOAT3& a, const dx::XMFLOAT3& c) {
        return dx::XMFLOAT3{a.x + (c.x - a.x) * k, a.y + (c.y - a.y) * k, a.z + (c.z - a.z) * k};
    };
    Views::Pose(mix(shot.eye0, shot.eye1), mix(shot.target0, shot.target1), shot.roll0 + (shot.roll1 - shot.roll0) * k);
    if (!g_camera || !g_camera->camera) return;
    g_camera->camera->fovYDegrees = shot.fov0 + (shot.fov1 - shot.fov0) * k - 1.6f * Kick(b);
    const float open = Openness(b);
    ColorGrading grade = g_grade;
    grade.enabled = true;
    grade.exposure = g_grade.exposure + 0.10f + 0.5f * Flash();
    grade.contrast = 1.18f - 0.08f * open;
    grade.saturation = 1.0f + 0.2f * open;
    g_camera->camera->grade = grade;
}

void HoldSound(int64_t start) {
    AudioStreamPtr stream = AudioService::OpenStream(ProjectFile(kHoldPath), true);
    if (!stream) return;
    g_s.loop = AudioService::PlayStreamAt(stream, AudioBus::Music, kStartDb, start);
    g_s.loopStart = start;
}

void UpdateClock(float dt) {
    if (g_taken)
    {
        g_s.clock = (kFilmBeats + g_ride.beats) * kBeat;
        return;
    }

    const float before = g_s.clock;
    g_s.clock += dt;
    if (g_s.loop != kInvalidVoice && AudioService::ClockFrames() >= g_s.loopStart) {
        const double run = static_cast<double>(AudioService::ClockFrames() - g_s.loopStart) / AudioService::SampleRate();
        const float heard = kFilmBeats * kBeat + static_cast<float>(run);
        if (std::fabs(heard - g_s.clock) > 0.08f) g_s.clock = heard;
        return;
    }
    if (g_s.track == kInvalidVoice || !AudioService::TrackPlaying()) return;
    const double heard = AudioService::TrackTime();
    if (heard < 0.0) return;
    g_s.clock = std::max(before, static_cast<float>(heard));
    const double left = kFilmBeats * kBeat - heard;
    if (!g_s.scheduled && left < 1.5) {
        g_s.scheduled = true;
        HoldSound(AudioService::ClockFrames() + static_cast<int64_t>(std::max(0.0, left) * AudioService::SampleRate()));
    }
}

void LeaveFilm() {
    if (g_s.stage != Stage::Film) return;
    g_s.stage = Stage::Desk;
    if (g_camera && g_camera->camera) {
        g_camera->camera->fovYDegrees = g_fov;
        g_camera->camera->grade = g_grade;
    }
    if (Beat() < kFilmBeats - 1.0f) {
        AudioService::StopTrack();
        g_s.track = kInvalidVoice;
        g_s.clock = kFilmBeats * kBeat;
        if (g_s.loop == kInvalidVoice) HoldSound(AudioService::ClockFrames() + AudioService::SampleRate() / 20);
    }
    if (g_s.loop != kInvalidVoice) AudioService::SetVoiceVolumeDb(g_s.loop, kHoldDb, 2.5f);
    g_s.drift = 0.0f;
    StartCoroutine(CinematicBars::Hide(), g_owner);
    Views::SetCinematic(false);
    Views::GoTo("Mesa_Encendido");
    fase3::Notify("Reactor sustained", true);
}

void RestoreStage() {
    if (g_camera && g_camera->camera) {
        g_camera->camera->fovYDegrees = g_fov;
        g_camera->camera->grade = g_grade;
    }
    const auto restore = [](const Rig& rig) {
        rig.node->transform.position[0] = rig.pos.x;
        rig.node->transform.position[1] = rig.pos.y;
        rig.node->transform.position[2] = rig.pos.z;
        rig.node->light->intensity = rig.intensity;
        rig.node->light->color = rig.color;
        rig.node->light->range = rig.range;
    };
    for (const Rig& rig : g_rigs) restore(rig);
    for (const Rig& rig : g_room) {
        restore(rig);
        rig.node->active = false;
    }
}

void End(bool closing = false) {
    ClearLens();
    for (GameObject* node : g_s.beams) {
        if (node) node->active = false;
    }
    g_taken = false;
    if (g_s.debris) g_s.debris->active = false;
    if (g_s.blast) g_s.blast->active = false;
    if (g_s.screen) *g_s.screen = g_s.saved;
    if (g_s.track != kInvalidVoice) AudioService::StopTrack();
    if (g_s.loop != kInvalidVoice) AudioService::FadeOutVoice(g_s.loop, 0.8f);
    g_s.track = kInvalidVoice;
    g_s.loop = kInvalidVoice;
    if (g_s.stage == Stage::Film) {
        if (!closing) StartCoroutine(CinematicBars::Hide(), g_owner);
        Views::SetCinematic(false);
    }
    if (g_s.stage != Stage::Off) RestoreStage();
    g_s.stage = Stage::Off;
    g_p.permit = false;
    g_p.key = false;
    g_p.cover = false;
    g_s.drift = 0.0f;
}

void UpdateDrift(float dt) {
    if (g_taken)
    {
        g_s.drift = g_ride.drift;
        return;
    }

    if (g_s.stage == Stage::Film) {
        g_s.drift = 0.0f;
        return;
    }
    const float goal = fase3::Imbalance();
    const float tremble = 0.012f * (1.0f + 6.0f * std::fabs(g_s.drift)) * std::sin(g_s.clock * 7.3f) * std::sin(g_s.clock * 2.1f);
    g_s.drift += (goal - g_s.drift) * (1.0f - std::exp(-0.32f * dt)) + tremble * std::min(1.0f, 4.0f * dt);
    const float off = std::fabs(g_s.drift);
    const std::string side = g_s.drift < 0.0f ? "left" : "right";
    const int alarm = off > 0.62f ? 2 : (off > 0.28f ? 1 : 0);
    if (alarm > g_s.alarm) {
        Beep(alarm == 2);
        fase3::Notify(alarm == 2 ? "Crossing close to the " + side + " emitter" : "Crossing drifts " + side, false);
    } else if (alarm == 0 && g_s.alarm > 0) {
        fase3::Notify("Crossing back at centre", true);
    }
    g_s.alarm = alarm;
    g_s.overheat = off > 0.92f ? g_s.overheat + dt : std::max(0.0f, g_s.overheat - dt);
    if (g_s.overheat > 4.0f) {
        Log::Info(L"[f4] el choque llego al emisor: final por desbalance");
        End();
        g_s.overheat = 0.0f;
        g_s.alarm = 0;
        Beep(true);
        fase3::Notify("Beams dumped: " + side + " emitter hit", false);
    }
}

const char* const kOwned[] = {"Disparo_Llave", "Disparo_Boton_Tapa", "Disparo_Boton", "Disparo_Energia_Aguja"};
constexpr float kHeader = 18.0f;
constexpr float kSpotGoal = 17.0f;
constexpr int kScanEdge = 6;

const UiColor kHead{0.45f, 0.85f, 1.0f, 1.0f};
const UiColor kOk{0.45f, 1.0f, 0.55f, 1.0f};
const UiColor kBad{1.0f, 0.4f, 0.32f, 1.0f};
const UiColor kDim{0.62f, 0.7f, 0.78f, 1.0f};
const UiColor kWarn{1.0f, 0.80f, 0.30f, 1.0f};
const UiColor kFrame{0.35f, 0.5f, 0.62f, 1.0f};

template <typename... Args>
std::string Format(const char* pattern, Args... args) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), pattern, args...);
    return buf;
}

float HeadBar(int pump) { return 12.0f + 3.0f * static_cast<float>(fase1::PumpFlow(pump) + g_p.wear[pump]); }

bool PumpLevel(int pump) { return fase1::PumpRunning(pump) && std::fabs(HeadBar(pump) - kHeader) < 0.5f; }

int PumpsLevel() {
    int n = 0;
    for (int i = 0; i < 4; ++i) n += PumpLevel(i) ? 1 : 0;
    return n;
}

int LensX() { return fase2::Sector(0) + fase2::Sector(2); }
int LensY() { return fase2::Sector(1) + fase2::Sector(3); }

float Spot(int own, int other) {
    const float focus = static_cast<float>(own) - 0.5f * static_cast<float>(other);
    return std::min(160.0f, kSpotGoal * std::pow(2.0f, std::fabs(3.0f - focus)));
}

float SpotX() { return Spot(LensX(), LensY()); }
float SpotY() { return Spot(LensY(), LensX()); }
bool Squeezed() { return LensX() == 6 && LensY() == 6; }

float Rate() {
    const float far = static_cast<float>(g_p.off[0] * g_p.off[0] + g_p.off[1] * g_p.off[1]);
    return std::exp(-far / 9.0f) * std::sqrt(kSpotGoal * kSpotGoal / (SpotX() * SpotY()));
}

bool Overlap() { return g_p.off[0] == 0 && g_p.off[1] == 0; }

void Remember() {
    for (int i = 0; i < 2; ++i) g_p.seen[i][g_p.off[i] + kScanEdge] = Rate();
}

bool Base() {
    return fase1::CryoHolding() && PumpsLevel() == 4 && Squeezed() && Overlap() && std::fabs(fase3::Imbalance()) < 0.01f &&
           fase2::Bank() >= 0.90f && fase1::EmergencyOk();
}

std::vector<Check> BuildChecks() {
    std::vector<Check> list;
    int pump = 0;
    while (pump < 3 && PumpLevel(pump)) ++pump;
    const std::string bomb = "Bomba" + std::to_string(pump + 1);
    const bool cold = fase1::CryoHolding();
    const bool turning = fase1::PumpRunning(pump);
    std::string hint = "Pump " + std::to_string(pump + 1) + ": " + (HeadBar(pump) > kHeader ? "lower" : "raise") + " its lever to 18 bar";
    if (!turning) hint = "Start pump " + std::to_string(pump + 1) + ": all four share the collision heat";
    if (!cold) hint = "Cryogenics lost: check pumps, valves and power";
    const bool there = cold && turning;
    list.push_back({cold && PumpsLevel() == 4, "HEADER", hint, there ? bomb : "Mesa_Refri", there ? bomb + "_Caudal" : "Mesa_" + bomb + "_Marcha"});

    const bool xFirst = LensX() != 6;
    const int a = xFirst ? 0 : 1;
    const bool up = (xFirst ? LensX() : LensY()) < 6;
    const int lo = fase2::Sector(a) <= fase2::Sector(a + 2) ? a : a + 2;
    const int pick = up ? lo : (lo == a ? a + 2 : a);
    list.push_back({Squeezed(), "SQUEEZE", std::string("Final focus: turn sector ") + std::to_string(pick + 1) + (up ? " up" : " down"),
                    "Imanes_Sectores", "Sector" + std::to_string(pick + 1) + "_Campo"});

    const int beam = g_p.off[0] != 0 ? 0 : 1;
    list.push_back({Overlap(), "SCAN", beam == 0 ? "Scan beam 1 until the signal peaks" : "Scan beam 2 until the signal peaks",
                    "Mesa_Encendido", beam == 0 ? "Haz_Izq_Alineacion" : "Haz_Der_Alineacion"});

    const int bad = fase3::WorstInjector();
    const char* const names[4] = {"Iny1", "Iny2", "Iny4", "Iny5"};
    const std::string injector = names[std::max(0, bad)];
    list.push_back({bad < 0, "TRIM", "Rebalance injector " + injector.substr(3), "Pantalla_" + injector, injector + "_Energia"});
    list.push_back({fase2::Bank() >= 0.90f, "KICKER", "Charge the dump kickers", "Mesa_Potencia", "Mesa_Carga"});
    list.push_back({g_p.permit, "PERMIT", "Rearm: the optics changed, the old permit is void", "Mesa_Potencia", "Mesa_Rearme"});
    list.push_back({g_p.key, "KEY", "Turn the collision key", "Mesa_Encendido", "Disparo_Llave"});
    list.push_back({g_p.cover, "COVER", "Lift the collision cover", "Mesa_Encendido", "Disparo_Boton_Tapa"});
    return list;
}

const Check* Failing() {
    for (const Check& c : g_checks) {
        if (!c.ok) return &c;
    }
    return nullptr;
}

void TurnKey() {
    if (Running())
    {
        finales::RequestShutdown();
        return;
    }

    if (finales::Running())
    {
        return;
    }

    if (!g_p.key && !g_p.permit) {
        Beep(false);
        fase3::Notify("Key blocked: no collision permit", false);
        return;
    }
    g_p.key = !g_p.key;
    if (!g_p.key) g_p.cover = false;
    sfxfile::Play(g_p.key ? "interruptor_on" : "interruptor_off", -4.0f);
}

void LiftCover() {
    if (Running()) return;
    if (!g_p.cover && !g_p.key) {
        Beep(false);
        fase3::Notify("Cover locked: turn the key first", false);
        return;
    }
    g_p.cover = !g_p.cover;
    sfxfile::Play("tapa_levanta", -6.0f);
}

void PressCollide() {
    if (Running() || !g_p.ready || finales::Running()) return;
    g_p.press = 0.18f;
    sfxfile::Play("boton_pulsa", -4.0f);
    if (const Check* c = Failing()) {
        Beep(true);
        fase3::Notify(c->hint, false);
        return;
    }
    fase4::Start();
}

void ArmPrep() {
    std::mt19937 rng(std::random_device{}());
    const auto pick = [&rng](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    g_p = Prep{};
    g_p.wear[0] = pick(0, 1);
    g_p.wear[1] = 1 - g_p.wear[0];
    g_p.wear[2] = -1;
    g_p.wear[3] = -1;
    for (int i = 0; i < 2; ++i) {
        g_p.off[i] = pick(2, 4) * (pick(0, 1) == 0 ? -1 : 1);
        g_p.way[i] = pick(0, 1) == 0 ? -1 : 1;
        for (float& v : g_p.seen[i]) v = -1.0f;
    }
    g_p.rearmSeen = fase2::Rearms();
    g_p.ready = true;
    Remember();
    Log::Info(L"[f4] procedimiento listo");
}

void UpdatePrep(float dt) {
    g_p.press = std::max(0.0f, g_p.press - dt);
    if (!fase3::Done()) {
        if (g_p.ready) g_p = Prep{};
        g_checks.clear();
        g_place.clear();
        return;
    }
    if (!g_p.ready) ArmPrep();
    if (Running()) return;
    const int presses = fase2::Rearms();
    if (presses != g_p.rearmSeen) {
        g_p.rearmSeen = presses;
        g_p.permit = Base();
        fase3::Notify(g_p.permit ? "Collision permit granted" : "Collision permit refused", g_p.permit);
    } else if (g_p.permit && !Base()) {
        g_p.permit = false;
        Beep(true);
        fase3::Notify("Collision permit lost", false);
    }
    g_checks = BuildChecks();
}

std::string PlaceFor(const std::string& name) {
    const GameObject* box = focusnav::FindBox(name);
    if (!box || !box->parent) return std::string();
    const std::string group = box->parent->name;
    const std::string& current = Views::Current();
    if (current == group) return std::string();
    const GameObject* here = focusnav::FindBox(current);
    return here && here->parent && here->parent->name == group ? std::string() : group;
}

void DrawGuide() {
    g_place.clear();
    if (!g_p.ready || Running() || finales::Running() || GameFlow::Paused() || GameFlow::Current() != GameFlow::Stage::Playing || Views::Cinematic()) return;
    const Check* c = Failing();
    const std::string boxName = c ? c->box : "Mesa_Encendido";
    const std::string node = c ? c->node : "Disparo_Boton";
    g_place = PlaceFor(boxName);
    SetMapButtonGlow(!g_place.empty());
    const GameObject* box = focusnav::FindBox(boxName);
    const std::string& current = Views::Current();
    if (g_owner && box && !view_travel::Busy()) {
        const GameObject* target = nullptr;
        if (current == boxName) target = FindByPath(SceneService::MutableRoots(), ("Mandos/" + node).c_str());
        else if (box->parent && box->parent->name == current) target = box;
        if (target) ghost_frame::ShowGuide(*g_owner, target);
    }
    UiDrawList& ui = UiService::Frame();
    const float right = UiService::Width() - 6.0f;
    float y = SafeArea::Get().top + 7.0f + 4.0f * (chip::kHeight + 4.0f);
    int closed = 0;
    for (const Check& k : g_checks) closed += k.ok ? 1 : 0;
    chip::DrawRight(ui, right, y, "INTERLOCKS " + std::to_string(closed) + "/" + std::to_string(g_checks.size()), c ? kWarn : kOk, 0.8f);
    y += chip::kHeight + 4.0f;
    if (!c) chip::DrawRight(ui, right, y, "PRESS COLLIDE", kOk, 0.9f);
    else if (std::string(c->tag) == "SCAN") chip::DrawRight(ui, right, y, Format("SIGNAL %d%%", static_cast<int>(Rate() * 100.0f + 0.5f)), kWarn, 0.9f);
}

void Put(UiDrawList& ui, float x, float y, const std::string& text, const UiColor& color, int scale = 1) {
    ui.AddText(x, y, text, color, scale);
}

void PaintPump(UiDrawList& ui, int i) {
    const float head = HeadBar(i);
    const bool good = PumpLevel(i);
    const UiColor color = good ? kOk : kBad;
    Put(ui, 4.0f, 2.0f, Format("PUMP %d  HEADER 18 BAR", i + 1), kHead);
    Put(ui, 4.0f, 12.0f, fase1::PumpRunning(i) ? Format("%.0f BAR", head) : std::string("STOPPED"), color, 2);
    ui.AddRectOutline(UiRect{4.0f, 31.0f, 120.0f, 7.0f}, kFrame, 1.0f);
    ui.AddRect(UiRect{5.0f, 32.0f, std::clamp((head - 9.0f) / 18.0f, 0.0f, 1.0f) * 118.0f, 5.0f}, color);
    ui.AddRect(UiRect{5.0f + 59.0f, 29.0f, 1.0f, 11.0f}, kWarn);
    Put(ui, 4.0f, 43.0f, good ? "SHARES THE LOAD" : (head > kHeader ? "OVERPOWERS THE REST" : "BACKFLOW THROUGH IT"), color);
}

void PaintFocus(UiDrawList& ui) {
    const float x = SpotX();
    const float y = SpotY();
    Put(ui, 4.0f, 2.0f, "FINAL FOCUS  BETA* 0.55 M", kHead);
    const float cx = 142.0f;
    const float cy = 42.0f;
    const float w = std::clamp(x * 0.42f, 3.0f, 34.0f);
    const float h = std::clamp(y * 0.42f, 3.0f, 30.0f);
    for (int i = 0; i < 48; ++i) {
        const float a = static_cast<float>(i) * 0.1309f;
        ui.AddRect(UiRect{std::floor(cx + std::cos(a) * w), std::floor(cy + std::sin(a) * h), 1.0f, 1.0f}, Squeezed() ? kOk : kBad);
        ui.AddRect(UiRect{std::floor(cx + std::cos(a) * 7.0f), std::floor(cy + std::sin(a) * 7.0f), 1.0f, 1.0f}, kFrame);
    }
    Put(ui, 4.0f, 14.0f, Format("SPOT X %.0f UM", x), x < 18.0f ? kOk : kBad);
    Put(ui, 4.0f, 24.0f, Format("SPOT Y %.0f UM", y), y < 18.0f ? kOk : kBad);
    Put(ui, 4.0f, 34.0f, "TARGET 17 UM", kDim);
    Put(ui, 4.0f, 48.0f, Format("S1+S3 %d  SQUEEZE X", LensX()), LensX() == 6 ? kOk : kWarn);
    Put(ui, 4.0f, 58.0f, Format("S2+S4 %d  SQUEEZE Y", LensY()), LensY() == 6 ? kOk : kWarn);
    Put(ui, 4.0f, 68.0f, "EACH PAIR STRETCHES THE OTHER", kDim);
}

void PaintScan(UiDrawList& ui) {
    Put(ui, 4.0f, 2.0f, "LUMINOSITY SCAN", kHead);
    for (int i = 0; i < 2; ++i) {
        const float left = 6.0f + 66.0f * static_cast<float>(i);
        ui.AddRect(UiRect{left, 43.0f, 53.0f, 1.0f}, kFrame);
        for (int k = 0; k < 13; ++k) {
            const float x = left + 4.0f * static_cast<float>(k);
            const float v = g_p.seen[i][k];
            const bool here = k == g_p.off[i] + kScanEdge;
            if (v >= 0.0f) {
                const float h = 1.0f + 27.0f * std::min(1.0f, v);
                ui.AddRect(UiRect{x, 43.0f - h, 3.0f, h}, here ? kWarn : kDim);
            }
            if (here) ui.AddRect(UiRect{x, 45.0f, 3.0f, 2.0f}, kWarn);
        }
        Put(ui, left, 48.0f, i == 0 ? "BEAM 1" : "BEAM 2", g_p.off[i] == 0 ? kOk : kDim);
    }
    Put(ui, 140.0f, 12.0f, Format("%d%%", static_cast<int>(Rate() * 100.0f + 0.5f)), Overlap() ? kOk : kWarn, 2);
    Put(ui, 140.0f, 31.0f, "OF PEAK", kDim);
    Put(ui, 140.0f, 41.0f, Overlap() ? "OVERLAP" : "SCANNING", Overlap() ? kOk : kBad);
}

void PaintCrossing(UiDrawList& ui) {
    const float off = g_s.drift;
    const UiColor color = std::fabs(off) < 0.28f ? kOk : (std::fabs(off) < 0.62f ? kWarn : kBad);
    Put(ui, 4.0f, 2.0f, "CROSSING POINT", kHead);
    ui.AddRect(UiRect{12.0f, 28.0f, 190.0f, 1.0f}, kFrame);
    ui.AddRect(UiRect{107.0f, 20.0f, 1.0f, 17.0f}, kDim);
    ui.AddRect(UiRect{105.0f + std::clamp(off, -1.0f, 1.0f) * 92.0f, 23.0f, 5.0f, 11.0f}, color);
    Put(ui, 4.0f, 41.0f, Format("OFFSET %+.1f M", 10.4f * off), color);
    Put(ui, 112.0f, 41.0f, "LIMIT 12.7 M", kDim);
}

void PaintNext(UiDrawList& ui) {
    Put(ui, 4.0f, 2.0f, "PHASE 4  COLLISION", kHead);
    if (Running()) {
        Put(ui, 4.0f, 18.0f, "BEAMS COLLIDING", kOk, 2);
        return;
    }
    const Check* c = Failing();
    const std::string text = c ? c->hint : "PRESS COLLIDE";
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
    Put(ui, 4.0f, y, row, c ? kWarn : kOk);
}

void PaintChain(UiDrawList& ui) {
    Put(ui, 4.0f, 2.0f, "COLLISION INTERLOCKS", kHead);
    for (size_t i = 0; i < g_checks.size(); ++i) {
        const float x = 4.0f + 58.0f * static_cast<float>(i % 3);
        const float y = 14.0f + 11.0f * static_cast<float>(i / 3);
        Put(ui, x, y, g_checks[i].tag, g_checks[i].ok || Running() ? kOk : kBad);
    }
}

void PaintRate(UiDrawList& ui) {
    Put(ui, 4.0f, 2.0f, "COLLISION RATE", kHead);
    const float share = Running() ? 1.0f : Rate() * (4.0f / 1380.0f);
    Put(ui, 4.0f, 12.0f, Format("%.3f E34", share), Running() ? kOk : kWarn, 2);
    Put(ui, 4.0f, 31.0f, Running() ? "1380 BUNCHES IN STEP" : "4 PILOT BUNCHES IN STEP", kDim);
    Put(ui, 4.0f, 40.0f, Format("HEADER %d/4  %.2f K", PumpsLevel(), fase1::Temperature()), PumpsLevel() == 4 ? kOk : kWarn);
}

void DrawScreens() {
    if (!g_p.ready || (finales::Running() && !Running())) return;
    if (UiDrawList* ui = pantallas::Claim("Monitor1")) PaintNext(*ui);
    if (UiDrawList* ui = pantallas::Claim("Monitor4")) PaintChain(*ui);
    if (UiDrawList* ui = pantallas::Claim("Monitor5")) PaintRate(*ui);
    if (UiDrawList* ui = pantallas::Claim("Pantalla_Colision")) Running() ? PaintCrossing(*ui) : PaintScan(*ui);
    if (UiDrawList* ui = pantallas::Claim("Pantalla_Imanes")) PaintFocus(*ui);
    for (int i = 0; i < 4; ++i) {
        const std::string name = "Pantalla_Bomba" + std::to_string(i + 1);
        if (UiDrawList* ui = pantallas::Claim(name.c_str())) PaintPump(*ui, i);
    }
}

void BindPrep() {
    using fase3::Motion;
    fase3::Attach("Disparo_Llave", Motion::Turn, 90.0f, [] { return g_p.key ? 1.0f : 0.0f; }, [] { TurnKey(); });
    fase3::Attach("Disparo_Boton_Tapa", Motion::Tilt, -100.0f, [] { return g_p.cover ? 1.0f : 0.0f; }, [] { LiftCover(); });
    fase3::Attach("Disparo_Boton", Motion::Press, -0.008f, [] { return g_p.press > 0.0f ? 1.0f : 0.0f; }, [] { PressCollide(); });
    fase3::AttachNeedle("Disparo_Energia_Aguja", [] {
        if (Running()) return 0.85f * MainPower(Beat());
        return g_p.ready ? 0.5f * Rate() : 0.0f;
    });
}

}

namespace anomaly::fase4 {

void Init() {
    Shutdown();
    g_owner = FindByPath(SceneService::MutableRoots(), "Mandos");
    if (GameObject* lights = FindByPath(SceneService::MutableRoots(), "Luces")) {
        for (const auto& child : lights->children) {
            if (!child || !child->light) continue;
            const float* at = child->transform.position;
            const Rig rig{child.get(), child->light->intensity, dx::XMFLOAT3{at[0], at[1], at[2]}, child->light->color,
                          child->light->range};
            if (child->name.rfind("Acel_", 0) == 0) g_rigs.push_back(rig);
            if (child->name.rfind("Camara_", 0) == 0) g_room.push_back(rig);
        }
    }
    BindPrep();
    g_ready = true;
}

void Update(float dt) {
    if (!g_ready || GameFlow::Paused()) return;
    UpdatePrep(dt);
    DrawGuide();
    DrawScreens();
    if (g_s.stage == Stage::Off) return;
    UpdateClock(dt);
    const float b = Beat();
    g_s.flow += dt * FlowRate(b);
    if (g_s.stage == Stage::Film) {
        CinematicBars::Follow(4, Clamp01(b / kFilmBeats));
        const size_t lines = sizeof(kLines) / sizeof(kLines[0]);
        while (g_s.line < lines && b >= kLines[g_s.line].beat) {
            const Line& line = kLines[g_s.line++];
            CinematicBars::SetCaption(line.text, line.ok ? UiColor{1.0f, 0.78f, 0.46f, 1.0f} : UiColor{0.84f, 0.90f, 0.96f, 1.0f});
        }
        const int jolts = static_cast<int>(sizeof(kJolts) / sizeof(kJolts[0]));
        while (g_s.event < jolts && b >= kJolts[g_s.event].beat) {
            const Jolt& jolt = kJolts[g_s.event++];
            Views::Shake(jolt.amount, jolt.seconds);
        }
        if (CinematicSkip::Active() || b >= kFilmBeats) LeaveFilm();
    }
    UpdateDrift(dt);
    if (g_s.stage == Stage::Off) return;
    UpdateCamera();
    UpdateLights();
    UpdateBeams();
}

void Shutdown() {
    End(true);
    g_s = State{};
    g_ride = fase4::Ride{};
    g_p = Prep{};
    g_checks.clear();
    g_place.clear();
    g_rigs.clear();
    g_room.clear();
    g_owner = nullptr;
    g_camera = nullptr;
    g_ready = false;
}

bool Start() {
    if (!g_ready || !fase3::Done() || Running()) return false;
    g_camera = FindActiveCamera(SceneService::MutableRoots());
    if (!g_camera || !g_camera->camera) return false;
    g_fov = g_camera->camera->fovYDegrees;
    g_grade = g_camera->camera->grade;
    Build();
    g_s.clock = 0.0f;
    g_s.flow = 0.0f;
    g_s.drift = 0.0f;
    g_s.overheat = 0.0f;
    g_s.alarm = 0;
    g_s.event = 0;
    g_s.line = 0;
    g_s.scheduled = false;
    g_s.stage = Stage::Film;
    AudioService::StopTrack();
    g_s.track = AudioService::PlayTrackFile(ProjectFile(kStartPath), kStartDb, false);
    if (g_s.track == kInvalidVoice) Log::Warn(L"[f4] falta iniciado.ogg: la fase 4 arranca sin musica");
    Views::SetCinematic(true);
    StartCoroutine(CinematicBars::Show(), g_owner);
    Log::Info(L"[f4] iniciado en marcha");
    return true;
}

void Stop() {
    if (Running()) End();
}

bool Toggle() {
    if (g_s.stage == Stage::Film) {
        LeaveFilm();
        return true;
    }
    if (g_s.stage == Stage::Desk) {
        End();
        fase3::Notify("Beams dumped", true);
        return true;
    }
    return Start();
}

bool Running() { return g_s.stage != Stage::Off; }

bool Holding() { return g_s.stage == Stage::Desk; }

float Drift() { return g_s.drift; }
bool Owns(const std::string& name) {
    for (const char* owned : kOwned) {
        if (name == owned) return true;
    }
    return false;
}

const std::string& GuidePlace() { return g_place; }

bool Preparing() { return g_p.ready && !Running() && !finales::Running(); }

bool Adjustable() { return g_p.ready && g_s.stage != Stage::Film; }

void Scan(int beam, int direction) {
    if (!Preparing() || beam < 0 || beam > 1) return;
    const bool click = direction == 0;
    if (click && g_p.off[beam] == 0) {
        fase3::Notify(beam == 0 ? "Beam 1 is on the peak" : "Beam 2 is on the peak", true);
        return;
    }
    const int step = click ? g_p.way[beam] : direction;
    const float before = Rate();
    const int next = std::clamp(g_p.off[beam] + step, -kScanEdge, kScanEdge);
    if (next == g_p.off[beam]) g_p.way[beam] = -g_p.way[beam];
    g_p.off[beam] = next;
    Remember();
    sfxfile::Play("perilla", -8.0f);
    const float now = Rate();
    const std::string name = beam == 0 ? "Beam 1" : "Beam 2";
    if (g_p.off[beam] == 0) {
        sfxfile::Play("luz_tablero", -8.0f);
        fase3::Notify(name + " on the peak", true);
    } else if (click && now < before) {
        g_p.way[beam] = -g_p.way[beam];
        fase3::Notify(name + ": signal falls, turning back", false);
    } else {
        fase3::Notify(name + Format(": signal %d%%", static_cast<int>(now * 100.0f)), now > before);
    }
}

void SetHoldVolume(float volumeDb, float seconds)
{
    if (g_s.loop != kInvalidVoice)
    {
        AudioService::SetVoiceVolumeDb(g_s.loop, volumeDb, seconds);
    }
}

void RestoreHoldVolume(float seconds)
{
    SetHoldVolume(kHoldDb, seconds);
}

void Take(const Ride& ride)
{
    if (Running())
    {
        g_ride = ride;
        g_taken = true;
    }
}

void Drop()
{
    g_taken = false;
}

bool Taken()
{
    return g_taken;
}

dx::XMFLOAT3 Crossing()
{
    return {CrossX(), kAxisY, 26.0f};
}

bool SkipStep() {
    if (!Preparing()) return false;
    const Check* c = Failing();
    if (!c) {
        PressCollide();
        return true;
    }
    const std::string tag = c->tag;
    if (tag == "HEADER") {
        for (int i = 0; i < 4; ++i) fase1::SetPumpFlow(i, 2 - g_p.wear[i]);
        if (!fase1::CryoHolding()) fase1::Hurry(40.0f, 8.0f);
    } else if (tag == "SQUEEZE") {
        for (int i = 0; i < 4; ++i) fase2::SetSectorField(i, 3);
    } else if (tag == "SCAN") {
        g_p.off[0] = 0;
        g_p.off[1] = 0;
        Remember();
    } else if (tag == "TRIM") {
        fase3::MatchInjectors();
    } else if (tag == "KICKER") {
        fase2::ForceBeamPower();
    } else if (tag == "PERMIT") {
        g_p.permit = Base();
    } else if (tag == "KEY") {
        TurnKey();
    } else {
        LiftCover();
    }
    fase3::Notify("Skipped: " + tag, true);
    return true;
}

float InjectorReach(int injector) {
    if (injector < 0 || injector > 5) return 0.0f;
    return Smooth((Beat() - kTrimAt[injector] + 4.0f) / 3.0f);
}

float FoldLevel(Organ organ, int index) {
    const float b = Beat();
    const float i = static_cast<float>(index);
    const float kick = Kick(b);
    const float arm = Smooth((b - 32.0f) / 26.0f);
    if (organ == Organ::Iris) return 1.0f - 0.10f * kick;
    if (organ == Organ::Capsule) {
        const float turn = std::fmod(std::floor(b * 2.0f) + i * 3.0f, 8.0f) < 3.0f ? 1.0f : 0.25f;
        return 0.6f + (turn - 0.6f) * arm;
    }
    if (organ == Organ::Barrel) return 1.0f - 0.30f * kick - 0.5f * Flash();
    if (organ == Organ::Petal) return 1.0f - 0.18f * kick;
    return 1.0f;
}

float LampLevel(Organ organ, int side, int index, float depth) {
    const float b = Beat();
    const float i = static_cast<float>(index);
    if (organ == Organ::Injector) return 0.05f + 1.7f * std::min(1.4f, TrimPower(index, b));
    if (Blackout(b)) return organ == Organ::Core ? 0.8f + 1.4f * Frac(b * 0.5f) : 0.0f;
    const float seed = i + 31.0f * static_cast<float>(side);
    const float quiver = 0.85f + 0.15f * Unrest(seed, g_s.clock * 5.0f);
    const float open = Openness(b);
    const float back = b - 0.45f * (1.0f - depth);
    const float run = Kick(std::max(0.0f, back));
    const float step = std::floor(b * 4.0f);
    const float chase = std::fmod(step + i * 5.0f, 16.0f) < 3.0f ? 1.0f : 0.0f;
    if (b < kIgnite) {
        const float wake = Smooth((b - 32.0f) / 24.0f);
        if (organ == Organ::Core) return 0.35f + 1.4f * wake + 0.8f * run;
        return 0.05f + wake * (0.10f + 1.9f * run + 0.4f * chase * open) * quiver;
    }
    if (organ == Organ::Core) return (1.0f + 1.6f * MainPower(b)) * quiver;
    const float power = 0.35f + 0.65f * MainPower(b);
    if (organ == Organ::Capsule) return (0.12f + 1.7f * chase * (0.3f + open) + 0.6f * run) * quiver * power;
    return (0.12f + 0.55f * open + 1.8f * run) * quiver * power;
}

void PaintWall(float (&p)[8][4]) {
    Material* lens = LensMaterial();
    if (!lens) return;
    float (&q)[8][4] = reinterpret_cast<float (&)[8][4]>(lens->userParams);
    const float b = Beat();
    const float calm = Settings::ReduceFlashing() ? 0.3f : 1.0f;
    const bool dark = Blackout(b);
    const float open = Openness(b);
    const float kick = Kick(b);
    const float flash = Flash();
    const float shock = Shock(b);
    const float lean = g_s.drift;
    const float lit = Smooth((b - 24.0f) / 40.0f);
    const float fall = b < kIgnite ? 1.0f - Smooth(b / 4.0f) : 0.0f;
    p[1][1] = dark || Frozen(b) ? 0.0f : 0.46f * fall + 0.05f + (0.10f + 3.6f * open) * lit * (0.80f + 0.35f * calm * kick) + 1.4f * flash + 0.6f * shock;
    const float base = dark || Frozen(b) ? 0.0f : 0.10f + 0.22f * lit * (1.0f - open);
    p[1][2] = base + 1.5f * std::max(0.0f, -lean) + 0.5f * flash;
    p[1][3] = base + 1.5f * std::max(0.0f, lean) + 0.5f * flash;
    p[2][1] = 0.0f;
    p[2][3] = 1.0f - Smooth((b - 2.0f) / 6.0f);
    p[3][0] = 1.6f * g_s.clock;
    p[3][2] = 0.62f - 0.45f * Smooth((b - 40.0f) / 24.0f) + 0.30f * std::max(0.0f, std::fabs(lean) - 0.3f);
    p[3][3] = 0.0f;
    const float struck = g_taken ? g_ride.since : SinceBlast(b, b >= kFull ? kFull : kIgnite);
    p[4][0] = -100.0f;
    q[4][0] = LensTime(b);
    p[4][1] = 0.0f;
    p[4][2] = struck >= 0.0f && struck < 4.0f ? 34.0f * struck : -100.0f;
    p[4][3] = struck >= 0.0f && struck < 4.0f ? calm * (Frozen(b) ? 0.0f : 2.6f) * std::exp(-1.1f * struck) : 0.0f;
    float since = Frac(b);
    float force = calm * kick * std::exp(4.0f * since) * (1.35f - 0.95f * open);
    float speed = 62.0f;
    dx::XMFLOAT3 from{CrossX(), kAxisY, 26.0f};
    if (b < 32.0f) {
        int last = 0;
        for (int i = 0; i < 4; ++i) {
            if (b >= kTrimAt[i] && kTrimAt[i] >= kTrimAt[last]) last = i;
        }
        since = b - kTrimAt[last];
        from = kMuzzle[last];
        force = 1.5f * calm;
        speed = 14.0f;
    }
    p[6][0] = from.x;
    p[6][1] = from.y;
    p[6][2] = from.z;
    p[6][3] = dark ? -100.0f : speed * since;
    p[7][0] = dark || Frozen(b) ? 0.0f : force * std::exp(-(b < 32.0f ? 0.45f : 2.6f) * since);

    const float film = g_s.stage == Stage::Desk ? 0.12f : 1.0f;
    const float tense = 0.9f * std::max(0.0f, std::fabs(lean) - 0.1f);
    if (film < 1.0f) q[4][0] = 99.0f;
    q[5][3] = film * (0.22f + 0.40f * open + tense + calm * (0.50f * kick + 1.8f * flash + 1.1f * shock));
    q[7][1] = 0.5f;
    q[7][2] = 0.5f;
    q[7][3] = film * (0.34f * flash + 0.20f * shock);
    dx::XMFLOAT2 spot{};
    if (g_camera && g_camera->camera &&
        WorldToScreen(ComputeGameCameraView(*g_camera) *
                          ComputeGameCameraProjection(*g_camera->camera, ProjectType::Project3D, 426.0f / 240.0f),
                      {CrossX(), kAxisY, 26.0f}, 1.0f, 1.0f, spot)) {
        q[7][1] = std::clamp(spot.x, -0.5f, 1.5f);
        q[7][2] = std::clamp(spot.y, -0.5f, 1.5f);
    }
}

}

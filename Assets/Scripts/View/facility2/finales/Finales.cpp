#include "Finales.h"

#include "Energia.h"
#include "Lente.h"
#include "LibroDeFinales.h"
#include "LucesDeSala.h"
#include "Pared.h"
#include "Plano.h"
#include "Ruina.h"

#include "../Fase1.h"
#include "../Fase2.h"
#include "../Fase3.h"
#include "../Fase4.h"

#include "../../../Services/EndingToast.h"
#include "../../../Services/GameFlow.h"
#include "../../../Services/ScreenFlash.h"
#include "../../../Services/SfxFile.h"
#include "../../../Services/Sparks.h"
#include "../../../Services/Views.h"

#include "Engine/Audio/AudioService.h"
#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Animations.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Text.h"

#include <DirectXMath.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

using namespace strace;

namespace anomaly::finales
{

namespace
{

constexpr int kCoils = 16;
constexpr int kSides = 2;
constexpr float kQuenchGrace = 12.0f;

struct Coil
{
    CoilLook look = CoilLook::Normal;
    float age = 0.0f;
};

struct State
{
    Kind kind = Kind::None;
    bool filming = false;
    bool reporting = false;
    bool locked = false;
    std::string ending;
    float clock = 0.0f;
    float quiet = 0.0f;
    bool quenchAllowed = true;
    bool blackout = false;
    bool machineDead = false;
    bool quenchWanted = false;
    bool floodWanted = false;
    bool floodUsed = false;
    bool floodCover = false;
    float floodPress = 0.0f;
    float dischargePress = 0.0f;
    bool shutdownWanted = false;
    VoiceId track = kInvalidVoice;
    float trackFade = 0.0f;
    VoiceId loop = kInvalidVoice;
    bool loopStarted = false;
    float loopAt = 0.0f;
    float machineLight = 1.0f;
    GameObject* shots = nullptr;
    GameObject* camera = nullptr;
    float savedFov = 0.0f;
    std::array<std::array<Coil, kCoils>, kSides> coils{};
    std::vector<std::string> report;
};

State g_state;
bool g_ready = false;
bool g_resume = false;

std::wstring ProjectFile(const std::string& relative)
{
    std::wstring root = SceneService::ProjectRoot();

    if (!root.empty() && root.back() != L'/' && root.back() != L'\\')
    {
        root += L'/';
    }

    return root + Utf8ToWide(relative);
}

void StopLoop(float fadeSeconds)
{
    if (g_state.loop != kInvalidVoice)
    {
        AudioService::FadeOutVoice(g_state.loop, fadeSeconds);
    }

    g_state.loop = kInvalidVoice;
    g_state.loopStarted = false;
}

void PressFloodCover()
{
    g_state.floodCover = !g_state.floodCover;
    sfxfile::Play("tapa_levanta", -6.0f);
}

void PressFlood()
{
    g_state.floodPress = 0.2f;
    sfxfile::Play("boton_pulsa", -4.0f);

    if (!g_state.floodCover)
    {
        fase3::Notify("Lift the flood cover first", false);
        return;
    }

    RequestFlood();
}

void PressDischarge()
{
    g_state.dischargePress = 0.2f;
    sfxfile::Play("boton_pulsa", -4.0f);

    if (fase2::FieldTesla() < 0.5f)
    {
        fase3::Notify("Magnets are already empty", true);
        return;
    }

    if (Current() != Kind::CleanDump)
    {
        fase3::Notify("Discharge locked: the machine is running", false);
        return;
    }

    fase2::RampDown();
    fase3::Notify("Magnets discharging into the resistors", true);
}

GameObject* ActiveShot()
{
    if (!g_state.shots)
    {
        return nullptr;
    }

    for (const auto& child : g_state.shots->children)
    {
        if (child && child->active && child->camera)
        {
            return child.get();
        }
    }

    return nullptr;
}

void FollowShot()
{
    GameObject* shot = ActiveShot();

    if (!shot)
    {
        return;
    }

    const DirectX::XMMATRIX world = ComputeWorldMatrix(*shot);
    DirectX::XMFLOAT3 eye{};
    DirectX::XMFLOAT3 target{};
    DirectX::XMStoreFloat3(&eye, world.r[3]);
    DirectX::XMStoreFloat3(&target, DirectX::XMVectorAdd(world.r[3], DirectX::XMVector3Normalize(world.r[2])));
    Views::Pose(eye, target, shot->transform.rotation[2]);

    if (g_state.camera && g_state.camera->camera)
    {
        g_state.camera->camera->fovYDegrees = shot->camera->fovYDegrees;
    }
}

void StopFilm()
{
    if (!g_state.filming)
    {
        return;
    }

    if (g_state.shots)
    {
        Animations::StopOn(*g_state.shots);
    }

    if (g_state.camera && g_state.camera->camera)
    {
        g_state.camera->camera->fovYDegrees = g_state.savedFov;
    }

    g_state.filming = false;
    g_state.shots = nullptr;
}

void BindControls()
{
    fase3::Attach(
        "Mesa_Inundacion_Tapa", fase3::Motion::Tilt, -100.0f,
        []
        {
            return g_state.floodCover ? 1.0f : 0.0f;
        },
        []
        {
            PressFloodCover();
        });

    fase3::Attach(
        "Mesa_Inundacion", fase3::Motion::Press, -0.008f,
        []
        {
            return g_state.floodPress > 0.0f ? 1.0f : 0.0f;
        },
        []
        {
            PressFlood();
        });

    fase3::Attach(
        "Imanes_Descarga", fase3::Motion::Press, -0.008f,
        []
        {
            return g_state.dischargePress > 0.0f ? 1.0f : 0.0f;
        },
        []
        {
            PressDischarge();
        });
}

}

void Init()
{
    Shutdown();
    BindControls();
    luces::Collect();
    g_ready = true;
}

void ApplyBlackout()
{
    if (!g_state.blackout && !g_state.machineDead)
    {
        return;
    }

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

        const bool machine = lamp->name.rfind("Acel_", 0) == 0 || lamp->name.rfind("Camara_", 0) == 0;

        if (g_state.blackout || machine)
        {
            lamp->light->intensity = 0.0f;
        }
    }
}

void Shutdown()
{
    if (g_ready && g_state.filming)
    {
        Views::SetCinematic(false);
        StopFilm();
    }

    plano::Close();
    lente::Close();
    luces::Forget();
    Sparks::Clear();
    ruina::Forget();
    energia::Forget();
    pared::Release();
    g_state = State{};
    g_ready = false;
}

void Update(float deltaSeconds)
{
    if (!g_ready || GameFlow::Paused())
    {
        return;
    }

    g_state.floodPress = std::max(0.0f, g_state.floodPress - deltaSeconds);
    g_state.dischargePress = std::max(0.0f, g_state.dischargePress - deltaSeconds);
    g_state.quiet = std::max(0.0f, g_state.quiet - deltaSeconds);

    luces::Update(deltaSeconds);
    lente::Update(deltaSeconds);
    plano::Update(deltaSeconds);
    Sparks::Update(deltaSeconds);
    ApplyBlackout();
    energia::Update(deltaSeconds);
    ruina::Update(deltaSeconds);
    pared::Update(deltaSeconds);

    for (auto& ring : g_state.coils)
    {
        for (Coil& coil : ring)
        {
            coil.age += deltaSeconds;
        }
    }

    if (g_state.trackFade > 0.0f)
    {
        g_state.trackFade -= deltaSeconds;

        if (g_state.trackFade <= 0.0f)
        {
            AudioService::StopTrack();
        }
    }

    if (!Running())
    {
        return;
    }

    g_state.clock += deltaSeconds;

    if (AudioService::TrackPlaying())
    {
        const double heard = AudioService::TrackTime();

        if (heard > 0.0)
        {
            g_state.clock = static_cast<float>(heard);
        }
    }

    if (g_state.loop != kInvalidVoice && !g_state.loopStarted && g_state.clock >= g_state.loopAt)
    {
        AudioService::StopTrack();
        g_state.loopStarted = true;
    }

    if (g_state.filming)
    {
        FollowShot();
    }
}

Kind Current()
{
    return g_state.kind;
}

bool Running()
{
    return g_state.kind != Kind::None;
}

bool Filming()
{
    return g_state.filming;
}

bool Reporting()
{
    return g_state.reporting;
}

bool Locked()
{
    return g_state.locked && !g_state.filming;
}

const std::string& ReportedEnding()
{
    return g_state.ending;
}

void LockViews(bool locked)
{
    if (g_state.locked == locked)
    {
        return;
    }

    g_state.locked = locked;
    Views::SetCinematic(locked);
}

bool Begin(Kind kind, const std::string& musicFile, float volumeDb)
{
    if (!g_ready || Running())
    {
        return false;
    }

    g_state.kind = kind;
    g_state.clock = 0.0f;
    g_state.machineLight = 1.0f;
    ResetCoils();
    fase4::SetHoldVolume(-60.0f, 1.5f);
    PlayMusic(musicFile, volumeDb, false);
    Log::Info(L"[finales] empieza el final " + std::to_wstring(static_cast<int>(kind)));
    return true;
}

void Cancel(float fadeSeconds)
{
    if (!Running())
    {
        return;
    }

    StopFilm();
    fase4::Drop();
    pared::Release();
    plano::Close();
    lente::Close();
    luces::Restore(2.0f);
    LockViews(false);

    AudioService::SetVoiceVolumeDb(g_state.track, -60.0f, fadeSeconds);
    g_state.trackFade = fadeSeconds;
    StopLoop(fadeSeconds);
    fase4::RestoreHoldVolume(fadeSeconds);
    g_state.kind = Kind::None;
    g_state.quiet = kQuenchGrace;
    g_state.machineLight = 1.0f;
    ResetCoils();
    Log::Info(L"[finales] final evitado");
}

void HandOver()
{
    StopFilm();
    fase4::Drop();
    pared::Release();
    plano::Close();
    lente::Close();
    luces::Restore(2.0f);
    LockViews(false);
    g_state.kind = Kind::None;
    g_state.quiet = 0.0f;
    StopLoop(0.4f);
    AudioService::StopTrack();
}

void StartFilm(GameObject* shots)
{
    if (!Running() || g_state.filming || !shots)
    {
        return;
    }

    plano::Close();
    g_state.shots = shots;
    g_state.camera = FindActiveCamera(SceneService::MutableRoots());

    if (g_state.camera && g_state.camera->camera)
    {
        g_state.savedFov = g_state.camera->camera->fovYDegrees;
    }

    shots->active = true;
    Animations::Play(*shots);
    g_state.filming = true;
    Views::SetCinematic(true);
}

void Complete(const std::string& endingId)
{
    if (!Running() || g_state.reporting)
    {
        return;
    }

    g_state.reporting = true;
    g_state.ending = endingId;
    const bool isNew = LibroDeFinales::Get().Unlock(endingId);
    const FinalInfo* info = LibroDeFinales::Find(endingId);

    if (isNew && info)
    {
        EndingToast::PushText(info->title, LibroDeFinales::Get().Count(), LibroDeFinales::kCount);
    }

    Log::Info(L"[finales] completo: " + Utf8ToWide(endingId));
}

void PlayMusic(const std::string& musicFile, float volumeDb, bool loop)
{
    AudioService::StopTrack();
    StopLoop(0.25f);
    g_state.clock = 0.0f;
    g_state.trackFade = 0.0f;
    g_state.track = AudioService::PlayTrackFile(ProjectFile(musicFile), volumeDb, loop);

    if (g_state.track == kInvalidVoice)
    {
        Log::Warn(L"[finales] falta la musica " + Utf8ToWide(musicFile));
    }
}

void WaitInLoop(const std::string& loopFile, float volumeDb, float atSecond)
{
    if (g_state.loop != kInvalidVoice || !AudioService::TrackPlaying())
    {
        return;
    }

    AudioStreamPtr stream = AudioService::OpenStream(ProjectFile(loopFile), true);

    if (!stream)
    {
        Log::Warn(L"[finales] falta la espera " + Utf8ToWide(loopFile));
        return;
    }

    const double left = std::max(0.0, static_cast<double>(atSecond) - AudioService::TrackTime());
    const int64_t start = AudioService::ClockFrames() + static_cast<int64_t>(left * AudioService::SampleRate());
    g_state.loop = AudioService::PlayStreamAt(stream, AudioBus::Music, volumeDb, start);
    g_state.loopAt = atSecond;
    g_state.loopStarted = false;
}

void SetMusicVolume(float volumeDb, float seconds)
{
    if (g_state.track != kInvalidVoice)
    {
        AudioService::SetVoiceVolumeDb(g_state.track, volumeDb, seconds);
    }
}

float MusicTime()
{
    return g_state.clock;
}

bool CatchQuench()
{
    if (!g_ready)
    {
        return false;
    }

    if (Running() || g_state.quiet > 0.0f)
    {
        return true;
    }

    if (!g_state.quenchAllowed)
    {
        return false;
    }

    if (!fase4::Holding())
    {
        return false;
    }

    g_state.quenchWanted = true;
    return true;
}

void RequestQuench()
{
    g_state.quenchWanted = true;
}

void AllowQuench(bool allowed)
{
    g_state.quenchAllowed = allowed;
}

bool TakeQuench()
{
    const bool wanted = g_state.quenchWanted;
    g_state.quenchWanted = false;
    return wanted;
}

void RequestFlood()
{
    if (Running())
    {
        return;
    }

    if (!fase1::Done())
    {
        fase3::Notify("No helium in the lines yet", false);
        return;
    }

    if (g_state.floodUsed)
    {
        fase3::Notify("The flood tank is empty", false);
        return;
    }

    g_state.floodWanted = true;
}

bool TakeFlood()
{
    const bool wanted = g_state.floodWanted;
    g_state.floodWanted = false;

    if (wanted)
    {
        g_state.floodUsed = true;
    }

    return wanted;
}

bool FloodUsed()
{
    return g_state.floodUsed;
}

bool RequestShutdown()
{
    if (Running() || !fase4::Holding())
    {
        return false;
    }

    g_state.shutdownWanted = true;
    return true;
}

bool TakeShutdown()
{
    const bool wanted = g_state.shutdownWanted;
    g_state.shutdownWanted = false;
    return wanted;
}

bool OwnsControl(const std::string& name)
{
    return name == "Mesa_Inundacion" || name == "Mesa_Inundacion_Tapa" || name == "Imanes_Descarga";
}

Coil* Find(int side, int index)
{
    if (side < 0 || side >= kSides || index < 0 || index >= kCoils)
    {
        return nullptr;
    }

    return &g_state.coils[side][index];
}

void SetCoil(int side, int index, CoilLook look)
{
    Coil* coil = Find(side, index);

    if (!coil || coil->look == look)
    {
        return;
    }

    coil->look = look;
    coil->age = 0.0f;
}

void ResetCoils()
{
    for (auto& ring : g_state.coils)
    {
        ring.fill(Coil{});
    }
}

float CapsuleGoal(int side, int index, float normal)
{
    const Coil* coil = Find(side, index);

    if (!coil)
    {
        return normal;
    }

    switch (coil->look)
    {
    case CoilLook::Dumped:
        return 0.35f;

    case CoilLook::Burned:
        return 0.72f + 0.10f * std::sin(coil->age * 19.0f) * std::exp(-0.8f * coil->age);

    case CoilLook::Bursting:
        return 1.0f + 1.7f * (1.0f - std::exp(-3.0f * coil->age));

    default:
        return normal;
    }
}

float LampLight(bool capsule, int side, int index, float normal)
{
    const Coil* coil = capsule ? Find(side, index) : nullptr;

    if (!coil)
    {
        return normal * g_state.machineLight;
    }

    switch (coil->look)
    {
    case CoilLook::Alive:
        return 0.85f + 0.25f * std::sin(coil->age * 2.0f + static_cast<float>(index));

    case CoilLook::Dumped:
        return 0.45f;

    case CoilLook::Burned:
        return 0.35f + 2.6f * std::exp(-0.35f * coil->age) * (0.8f + 0.2f * std::sin(coil->age * 23.0f));

    case CoilLook::Bursting:
        return 5.0f * std::exp(-1.6f * coil->age);

    default:
        return normal * g_state.machineLight;
    }
}

void TintLamp(bool capsule, int side, int index, DirectX::XMFLOAT3& glow)
{
    const Coil* coil = capsule ? Find(side, index) : nullptr;

    if (!coil || coil->look == CoilLook::Normal)
    {
        return;
    }

    const float power = std::max(glow.x, std::max(glow.y, glow.z));

    switch (coil->look)
    {
    case CoilLook::Alive:
        glow = {power * 0.72f, power * 0.90f, power};
        break;

    case CoilLook::Dumped:
        glow = {power * 0.10f, power * 0.80f, power * 0.45f};
        break;

    case CoilLook::Burned:
        glow = {power, power * 0.24f * std::exp(-0.12f * coil->age), power * 0.05f};
        break;

    default:
        glow = {power, power * 0.92f, power * 0.80f};
        break;
    }
}

void SetReport(const std::vector<std::string>& lines)
{
    g_state.report = lines;
}

const std::vector<std::string>& Report()
{
    return g_state.report;
}

void SetMachineLight(float level)
{
    g_state.machineLight = std::clamp(level, 0.0f, 1.0f);
}

float MachineLight()
{
    return g_state.machineLight;
}

void SetBlackout()
{
    g_state.blackout = true;
}

void KillMachineLights()
{
    g_state.machineDead = true;
}

void ResumeNextTime()
{
    g_resume = true;
}

bool TakeResume()
{
    const bool wanted = g_resume;
    g_resume = false;
    return wanted;
}

}

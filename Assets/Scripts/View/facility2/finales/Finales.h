#pragma once

#include <DirectXMath.h>

#include <string>
#include <vector>

namespace strace
{
struct GameObject;
}

namespace anomaly::finales
{

enum class Kind
{
    None,
    Domino,
    ThinAir,
    CleanDump
};

enum class CoilLook
{
    Normal,
    Alive,
    Dumped,
    Burned,
    Bursting
};

void Init();
void Shutdown();
void Update(float deltaSeconds);

Kind Current();
bool Running();
bool Filming();
bool Reporting();
bool Locked();
const std::string& ReportedEnding();

void LockViews(bool locked);

bool Begin(Kind kind, const std::string& musicFile, float volumeDb);
void Cancel(float fadeSeconds);
void HandOver();
void StartFilm(strace::GameObject* shots);
void Complete(const std::string& endingId);

void PlayMusic(const std::string& musicFile, float volumeDb, bool loop);
void WaitInLoop(const std::string& loopFile, float volumeDb, float atSecond);
void SetMusicVolume(float volumeDb, float seconds);
float MusicTime();

bool CatchQuench();
void RequestQuench();
bool TakeQuench();
void AllowQuench(bool allowed);

void RequestFlood();
bool TakeFlood();
bool FloodUsed();

bool RequestShutdown();
bool TakeShutdown();

bool OwnsControl(const std::string& name);

void SetCoil(int side, int index, CoilLook look);
void ResetCoils();
float CapsuleGoal(int side, int index, float normal);
float LampLight(bool capsule, int side, int index, float normal);
void TintLamp(bool capsule, int side, int index, DirectX::XMFLOAT3& glow);

void SetMachineLight(float level);
float MachineLight();
void SetBlackout();
void KillMachineLights();

void SetReport(const std::vector<std::string>& lines);
const std::vector<std::string>& Report();

void ResumeNextTime();
bool TakeResume();

}

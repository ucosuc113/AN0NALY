#pragma once
#include "Fase3.h"

namespace anomaly::fase4 {

void Init();
void Update(float deltaSeconds);
void Shutdown();

bool Start();
void Stop();
bool Toggle();
bool Running();
bool Holding();
float Drift();
bool Owns(const std::string& name);
const std::string& GuidePlace();
bool Preparing();
bool Adjustable();
void Scan(int beam, int direction);
bool SkipStep();
void SetHoldVolume(float volumeDb, float seconds);
void RestoreHoldVolume(float seconds);

struct Ride
{
    float beats = 0.0f;
    float drift = 0.0f;
    float power = 1.0f;
    float wide = 1.0f;
    float core = 1.0f;
    float cut[6] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    float fail[8] = {};
    float since = -1.0f;
};

void Take(const Ride& ride);
void Drop();
bool Taken();
DirectX::XMFLOAT3 Crossing();

float InjectorReach(int injector);
float FoldLevel(fase3::Organ organ, int index);
float LampLevel(fase3::Organ organ, int side, int index, float depth);
void PaintWall(float (&params)[8][4]);

}

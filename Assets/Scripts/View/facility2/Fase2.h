#pragma once
#include "Engine/UI/UiDrawList.h"
#include <string>

namespace anomaly::fase2 {

void Init();
void Update(float deltaSeconds);
void Shutdown();
bool Done();
bool Active();
void DrawMonitor(strace::UiDrawList& ui);
void DrawOverview(strace::UiDrawList& ui, int width, int height);
bool Owns(const std::string& name);
const std::string& GuidePlace();
bool SkipStep();
bool SkipPhase();
void Release();
int Split(int index);
int Sector(int index);
void SetSectorField(int index, int value);
float BusVoltage();
float Bank();
bool Charging();
bool TransferClosed();
int Rearms();
int Kicks();
void SetBeamHeat(float kelvin);
void SetDrive(float factor);
void ForceBeamPower();
float FieldTesla();
void RampDown();
}

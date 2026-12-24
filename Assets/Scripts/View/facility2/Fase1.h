#pragma once

#include <string>

namespace anomaly::fase1 {

void Init();
void Update(float deltaSeconds);
void Shutdown();
bool Done();
bool Active();
bool Mains();
const std::string& GuidePlace();
const std::string& ObjectiveTitle();
const std::string& ObjectiveText();
float Temperature();
bool CryoHolding();
void SetMagnetHeat(float kelvin);
void KickTemperature(float kelvin);
int PumpFlow(int pump);
bool PumpRunning(int pump);
bool PumpTripped(int pump);
float PumpHeat(int pump);
float PumpTripSeconds(int pump);
bool ValveOpen(int valve);
float TankLevel(int valve);
bool LineClosed(int line);
void OpenLine(int line);
bool EmergencyOk();
bool CutClosed();
float LoadUnits();
void CloseLine(int line);
void FixEmergency();
void SetPumpFlow(int pump, int level);
void Hurry(float scale, float seconds);
bool SkipStep();
bool SkipPhase();
void Settle();

}

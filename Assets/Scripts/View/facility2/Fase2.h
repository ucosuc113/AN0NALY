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

}
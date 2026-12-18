#pragma once

#include "Engine/Scene/GameObject.h"
namespace anomaly {

void DrawHoverOutline(strace::GameObject& owner, float deltaSeconds);

void DrawMonitorNav(float deltaSeconds);

int DrawNavArrows(float deltaSeconds, bool wanted, bool hasPrev, bool hasNext, float areaHeight);
void DrawBackBar(float deltaSeconds);
bool DrawMapButton(float deltaSeconds, bool wanted);
void SetMapButtonGlow(bool on);

}

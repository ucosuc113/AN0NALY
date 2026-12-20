#pragma once

#include "Engine/UI/UiDrawList.h"

namespace anomaly::pantallas {

void Init();
void Shutdown();
void Update(float deltaSeconds, bool mains);
strace::UiDrawList* Claim(const char* name);
bool Size(const char* name, int& width, int& height);
bool Busy();

}

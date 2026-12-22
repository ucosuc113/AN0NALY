#pragma once

#include <string>

#include "Engine/UI/UiDrawList.h"

namespace anomaly::boot {

enum class Role { Power, Cooling, Injector, Magnet, Core };

inline constexpr float kSeconds = 4.2f;
inline constexpr float kShortStart = 2.66f;

void Queue(int width, int height, Role role, const std::string& title);
void Bake(float milliseconds);
void Forget();
void Draw(strace::UiDrawList& ui, int width, int height, float time, Role role, const std::string& title);

}

namespace anomaly::pantallas {

void Init();
void Shutdown();
void Update(float deltaSeconds, bool mains);
strace::UiDrawList* Claim(const char* name);
bool Size(const char* name, int& width, int& height);
bool Busy();

}

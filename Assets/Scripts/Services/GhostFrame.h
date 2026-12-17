#pragma once

#include "Engine/Scene/GameObject.h"


namespace anomaly::ghost_frame {

inline constexpr const char* kName = "HoverGhost";

void Show(strace::GameObject& owner, const strace::GameObject* target, float intensity);

}

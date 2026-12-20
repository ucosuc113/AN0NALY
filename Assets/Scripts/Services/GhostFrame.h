#pragma once

#include "Engine/Scene/GameObject.h"


namespace anomaly::ghost_frame {

inline constexpr const char* kName = "HoverGhost";
inline constexpr const char* kGuideName = "GuideGhost";

void Show(strace::GameObject& owner, const strace::GameObject* target, float intensity);

void Forget();

bool ShowGuide(strace::GameObject& owner, const strace::GameObject* target);

}

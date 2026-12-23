#pragma once

#include "Engine/UI/UiDrawList.h"

namespace strace {
struct GameObject;
}

namespace anomaly {

class CinematicSkip {
public:
    static void Install();
    static void Reset();
    static void Update(float deltaTime, strace::GameObject* owner);
    static void Draw(strace::UiDrawList& ui, float width, float height);
    static bool Active();
    static float Rate();

private:
    CinematicSkip() = delete;
};

}
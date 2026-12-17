#pragma once

#include "Engine/UI/UiDrawList.h"

namespace anomaly::accent {

inline strace::UiColor& Slot() {
    static strace::UiColor color{1.0f, 0.52f, 0.14f, 1.0f};
    return color;
}

inline bool& BlueFlag() {
    static bool blue = false;
    return blue;
}

inline void UseBlue() {
    Slot() = strace::UiColor{0.50f, 0.82f, 1.0f, 1.0f};
    BlueFlag() = true;
}

inline void UseOrange() {
    Slot() = strace::UiColor{1.0f, 0.52f, 0.14f, 1.0f};
    BlueFlag() = false;
}

inline bool IsBlue() { return BlueFlag(); }

}
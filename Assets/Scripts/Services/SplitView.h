#pragma once
#include "Engine/UI/UiDrawList.h"
#include <string>

namespace strace {
struct GameObject;
}

namespace anomaly {

class SplitView {
public:
    static void Install(strace::GameObject* owner);
    static bool Ready();
    static void Reset();
    static void Claim(const std::string& view, const strace::GameObject* camera, const std::string& label);
    static bool Claims(const std::string& view);
    static void OpenClaimed(const std::string& view);
    static void Open();
    static void Close();
    static bool IsOpen();
    static void Draw(strace::UiDrawList& ui, float deltaSeconds);
    static bool CursorInPane(float y);
    static const strace::GameObject* PaneCamera();
    static float PaneTop();
    static float SlideOffset();
    static float PaneHeight();

private:
    SplitView() = delete;
};

}

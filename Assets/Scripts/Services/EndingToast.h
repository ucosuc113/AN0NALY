#pragma once
#include "Engine/UI/UiDrawList.h"

#include <string>

namespace anomaly {

class EndingToast {
public:
    static void Push(const std::string& endingId);
    static void PushText(const std::string& title, int seen, int total);
    static void Reset();
    static void Draw(strace::UiDrawList& ui, float width, float dt);

private:
    EndingToast() = delete;
};

}

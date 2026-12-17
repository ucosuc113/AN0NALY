#include "../Services/Views.h"
#include "../Services/Settings.h"
#include "../Services/Accent.h"

#include "Engine/Gameplay/GameTime.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiService.h"

#include <cmath>
#include <algorithm>
#include <cstdlib>
#include <string>

using namespace strace;
using namespace anomaly;

class FpsCounter : public IScript {
public:
    void OnUpdate(float) override {

        if (GameTime::RawDelta() > 1.0f) return;
        m_time += GameTime::RawDelta();
        ++m_frames;
        if (m_time >= 0.5f) {
            m_text = std::to_string((int)std::lround(m_frames / m_time)) + " FPS";
            m_time = 0.0f;
            m_frames = 0;
        }
        if (!Settings::On("show_fps") || m_text.empty()) return;

        const float screenW = UiService::ScreenWidth(), screenH = UiService::ScreenHeight();
        if (screenW <= 0.0f) return;
        const size_t space = m_text.find(' ');
        const std::string number = m_text.substr(0, space);
        const int fps = std::atoi(number.c_str());
        const int k = std::max(1, static_cast<int>(std::lround(screenH / 360.0f)));
        const float u = static_cast<float>(k), line = std::max(1.0f, u * 0.5f);
        const float nw = static_cast<float>(MeasureTextWidth(number)) * u;
        const float w = nw + static_cast<float>(MeasureTextWidth("FPS")) * u + 13.0f * u, h = 15.0f * u;
        const float x = screenW - w - 6.0f * u;
        const float y = Views::Cinematic() ? screenH * 15.0f / 180.0f : 6.0f * u;
        UiDrawList& ui = UiService::Screen();
        ui.AddRect(UiRect{x, y, w, h}, UiColor{0.012f, 0.012f, 0.016f, 0.82f});
        const UiColor frame{0.3f, 0.3f, 0.33f, 0.9f}, orange = anomaly::accent::Slot();
        ui.AddRectOutline(UiRect{x, y, w, h}, frame, line);
        const float arm = 4.0f * u, thick = line * 2.0f;
        ui.AddRect(UiRect{x, y, arm, thick}, orange);
        ui.AddRect(UiRect{x, y, thick, arm}, orange);
        ui.AddRect(UiRect{x + w - arm, y + h - thick, arm, thick}, orange);
        ui.AddRect(UiRect{x + w - thick, y + h - arm, thick, arm}, orange);
        const UiColor value = fps < 30 ? UiColor{1.0f, 0.25f, 0.2f, 1.0f}
                              : fps < 50 ? orange
                                         : UiColor{0.96f, 0.95f, 0.92f, 1.0f};
        ui.AddText(x + 5.0f * u, y + 4.0f * u, number, value, k);
        ui.AddText(x + 8.0f * u + nw, y + 4.0f * u, "FPS", UiColor{0.42f, 0.42f, 0.48f, 1.0f}, k);
    }

private:
    float m_time = 0.0f;
    int m_frames = 0;
    std::string m_text;
};

STRACE_REGISTER_SCRIPT(FpsCounter)

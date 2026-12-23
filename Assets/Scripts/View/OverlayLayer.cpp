#include "../Services/CinematicSkip.h"
#include "../Services/ClampPrompts.h"
#include "../Services/EndingToast.h"
#include "../Services/RestoreScreen.h"
#include "../Services/ScreenFlash.h"

#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/UI/UiService.h"

using namespace strace;
using namespace anomaly;

class OverlayLayer : public IScript {
public:
    void OnStart() override {
        CinematicSkip::Reset();
        CinematicSkip::Install();
    }

    void OnDestroy() override { CinematicSkip::Reset(); }

    void OnUpdate(float dt) override {
        CinematicSkip::Update(dt, gameObject);
        UiDrawList& ui = UiService::Frame();
        const float w = UiService::Width();
        const float h = UiService::Height();
        ClampPrompts::Draw(ui);
        ScreenFlash::Draw(ui, w, h);
        RestoreScreen::Draw(ui, w, h);
        CinematicSkip::Draw(ui, w, h);
        EndingToast::Draw(ui, w, dt);
    }
};

STRACE_REGISTER_SCRIPT(OverlayLayer)
#include "../Services/ViewTravel.h"
#include "../Services/GameFlow.h"
#include "../Services/Views.h"

#include "Engine/Scene/GameObject.h"
#include "Engine/Diagnostics/Log.h"
#include "Engine/Input/InputService.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"

using namespace strace;
using namespace anomaly;

class CameraViews : public IScript {
public:
    void OnStart() override {
        GameObject* camera = FindActiveCamera(SceneService::MutableRoots());
        if (!camera) {
            Log::Error(L"[r1] CameraViews: no hay camara activa en la escena");
            return;
        }
        InputActions& input = InputService::Actions();
        input.BindKey("view_back", Key::Backspace);
        input.BindKey("view_back", Key::Space);
        input.BindKey("view_prev", Key::A);
        input.BindKey("view_prev", Key::Left);
        input.BindKey("view_next", Key::D);
        input.BindKey("view_next", Key::Right);
        input.BindKey("view_room", Key::Digit1);
        input.BindKey("view_window", Key::Digit2);
        input.BindKey("view_panel", Key::Digit3);

        for (auto& child : gameObject->children) {
            if (camera && child->name == "Room") {
                child->transform = camera->transform;
            }
        }
        Views::SetContext(camera, gameObject);
    }

    void OnUpdate(float) override {
        if (!Views::Ready() || GameFlow::Paused()) return;
        InputActions& input = InputService::Actions();
        if (input.Pressed("view_back")) view_travel::Back();

        if (Views::Cinematic()) return;
        if (input.Pressed("view_room")) Views::GoTo("Room");
        if (input.Pressed("view_window")) Views::GoTo("Window");
        if (input.Pressed("view_panel")) Views::GoTo("Panel");
    }

    void OnDestroy() override { Views::ClearContext(); }
};

STRACE_REGISTER_SCRIPT(CameraViews)

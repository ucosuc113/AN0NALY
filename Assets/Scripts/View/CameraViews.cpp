// Instala las vistas de camara y las teclas que las recorren.
//
// Va en el nodo `CameraViews`, cuyos hijos (Room, Window, Panel) son los
// marcadores: su transform es donde queda la camara. Es la misma forma que en
// Godot, y a proposito - asi las vistas se siguen ajustando moviendo un nodo en
// el editor y no tocando codigo.
//
// La maquinaria de verdad esta en Services/Views.h; aqui solo queda lo que
// necesita un frame: encontrar la camara, y leer la entrada.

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
        // Las teclas de las vistas. Se enlazan aqui y no en GameRoot porque son
        // de este sistema: el dia que las vistas se vayan a su propio paquete
        // (R7), sus enlaces se van con ellas.
        InputActions& input = InputService::Actions();
        input.BindKey("view_back", Key::Escape);
        input.BindKey("view_back", Key::Backspace);
        input.BindKey("view_back", Key::Space);
        input.BindKey("view_prev", Key::A);
        input.BindKey("view_prev", Key::Left);
        input.BindKey("view_next", Key::D);
        input.BindKey("view_next", Key::Right);
        input.BindKey("view_room", Key::Digit1);
        input.BindKey("view_window", Key::Digit2);
        input.BindKey("view_panel", Key::Digit3);

        // LA CAMARA SE QUEDA DONDE SE PUSO EN EL EDITOR. La vista de la sala
        // copia a `Camera3D` en el marcador `Room` en vez de al reves: antes el
        // marcador pisaba la posicion y moverla en el Editor no hacia nada.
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
        // Las tres directas son un atajo de desarrollo, no del juego: en
        // AN0MALY a la vista del panel se llega clicando el escritorio
        // (PanelDesk). Existen porque una corrida sin nadie mirando no puede
        // hacer clic, y porque encuadrar una captura a mano vale mucho.
        if (Views::Cinematic()) return;
        if (input.Pressed("view_room")) Views::GoTo("Room");
        if (input.Pressed("view_window")) Views::GoTo("Window");
        if (input.Pressed("view_panel")) Views::GoTo("Panel");
    }

    void OnDestroy() override { Views::ClearContext(); }
};

STRACE_REGISTER_SCRIPT(CameraViews)

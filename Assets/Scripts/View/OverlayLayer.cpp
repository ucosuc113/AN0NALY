// La capa de ARRIBA de la UI: lo que tiene que quedar encima de todo lo demas.
//
// POR QUE ES UN SCRIPT APARTE, Y EL ULTIMO
//
// La UI de este motor se dibuja en el orden en que se pide (`UiDrawList`), y
// los scripts de un nodo corren en el orden en que la escena los lista. En
// Godot esto eran CanvasLayers con su numero de capa - el HUD en la 2, las
// franjas de cine en la 5, la transicion en la 6, el destello y la pantalla de
// "restableciendo" mas arriba - y el numero decidia quien tapa a quien sin
// importar quien dibujara primero.
//
// Aqui el numero es la POSICION en la lista de scripts del nodo raiz. Este va
// ultimo, y dibuja en el orden de las capas del original lo que tiene que
// quedar arriba: los cercos de rescate (HudLayer), y encima el destello
// (FlashLayer). Lo que R7 agregue arriba de eso - la pantalla de
// restablecimiento, el aviso de final, la pausa - se agrega aqui, en su orden,
// en vez de depender de en que lugar de la lista quedo cada script.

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
    void OnUpdate(float dt) override {
        UiDrawList& ui = UiService::Frame();
        const float w = UiService::Width();
        const float h = UiService::Height();
        ClampPrompts::Draw(ui);
        ScreenFlash::Draw(ui, w, h);
        // La pantalla de restablecimiento, encima del destello: llega a negro
        // sobre lo que haya quedado de la explosion.
        RestoreScreen::Draw(ui, w, h);
        // El aviso de final, encima de todo (ending_toast.gd).
        EndingToast::Draw(ui, w, dt);
    }
};

STRACE_REGISTER_SCRIPT(OverlayLayer)

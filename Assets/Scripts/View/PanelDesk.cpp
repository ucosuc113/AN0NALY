// El escritorio del panel: clicarlo entra en la vista del panel.
//
// Es la version chica de `mesh_interactable.gd`, que en Godot era la clase de
// la que heredaban el boton y la palanca y cuyo trabajo propio era justamente
// este: "al hacer clic, abri esta vista". Lo que NO se porta todavia es su
// resaltado al pasar el puntero, que son dos shaders sobre una copia del
// material de la instancia (ver el comentario de Data/PanelTuning.h).

#include "../Services/ViewTravel.h"
#include "../Services/GameWorld.h"
#include "../Services/Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"

using namespace strace;
using namespace anomaly;

class PanelDesk : public IScript, public Interactable {
public:
    void OnStart() override {
        GameWorld::Register(gameObject, this);
        Log::Info(L"[r1] escritorio del panel listo");
    }

    void OnDestroy() override { GameWorld::Unregister(gameObject); }

    // Solo desde la sala: estando ya en el panel, el escritorio ocupa media
    // pantalla y clicarlo no puede llevar a ningun lado.
    bool InteractEnabled() const override { return Views::Ready() && Views::AtHome(); }

    void OnClicked(const strace::RaycastHit&) override { view_travel::Go("Panel"); }
};

STRACE_REGISTER_SCRIPT(PanelDesk)

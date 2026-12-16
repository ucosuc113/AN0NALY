// Una pieza que lleva la camara a otra vista, y a CUAL depende de desde donde se
// la mire. Port de `Proyectos godot/AN0MALY/scripts/focus_target.gd` (y del
// `mesh_interactable.gd` de la puerta, que es el caso de una sola ruta).
//
// Es lo que permite anidar enfoques. La mesa de la sala de emergencia:
//
//     desde "Room"       -> "Emergency"        (la vista general del cuartito)
//     desde "Emergency"  -> "EmergencyPanel"   (ya adentro, a la consola)
//
// Desde cualquier otra vista la pieza no responde - y sigue tapando el rayo,
// que es lo correcto: es geometria.
//
// LAS RUTAS SALEN DEL NOMBRE, como el numero de fase de `PhaseButton`: en el
// original eran dos arreglos `@export` apareados y aqui un script no lleva
// campos. Los tres monitores tienen un hijo que se llama igual (MonitorFocus),
// asi que para ellos manda el nombre del PADRE.

#include "../Services/ViewTravel.h"
#include "../Data/EmergencyLayout.h"
#include "../Services/GameWorld.h"
#include "../Services/Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/Text.h"

#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;
using namespace anomaly::emergency;

namespace {

struct Route {
    const char* from;
    const char* to;
};

std::vector<Route> RoutesFor(const GameObject& node) {
    const std::string& name = node.name;
    const std::string parent = node.parent ? node.parent->name : std::string();
    // El ventanal (window_crystal.gd): desde la sala, a mirar el reactor.
    if (name == "Crystal") return {{"Room", "WindowNear"}};
    if (name == "DoorFocus") return {{"Room", kViewRoom}};
    if (name == "ConsoleFocus") return {{"Room", kViewRoom}, {kViewRoom, kViewPanel}};
    if (name == "MonitorFocus") {
        if (parent == kMonitorRight) return {{kViewRoom, kViewCooling}};
        if (parent == kMonitorLeft) return {{kViewRoom, kViewCore}};
        if (parent == kMonitorUp) return {{kViewRoom, kViewEnvelope}};
    }
    return {};
}

} // namespace

class FocusTarget : public IScript, public Interactable {
public:
    void OnStart() override {
        m_routes = RoutesFor(*gameObject);
        if (m_routes.empty()) {
            Log::Error(L"[r6b] FocusTarget en '" + Utf8ToWide(gameObject->name) +
                       L"': no tiene rutas para ese nombre - queda apagado");
            return;
        }
        GameWorld::Register(gameObject, this);
    }

    void OnDestroy() override { GameWorld::Unregister(gameObject); }

    // La vista del jugador va 45 cm mas cerca del cristal que la de `Window`,
    // que sigue siendo la de las cinematicas: de cerca, estas cortarian los
    // emisores de los lados.
    void OnUpdate(float) override {
        if (m_nearRegistered || gameObject->name != "Crystal" || !Views::Ready()) return;
        const GameObject* window = FindByPath(SceneService::Roots(), "CameraViews/Window");
        if (!window) return;
        const DirectX::XMFLOAT3 p = ComputeWorldPosition(*window);
        Views::Register("WindowNear", {p.x, p.y, p.z + 0.45f}, {p.x, p.y, p.z + 1.45f}, "Room");
        m_nearRegistered = true;
    }

    bool InteractEnabled() const override {
        const char* to = Target();
        return to && !Views::Cinematic() && Views::Has(to);
    }

    void OnClicked(const RaycastHit&) override {
        if (const char* to = Target(); to && !Views::Cinematic()) view_travel::Go(to);
    }

private:
    const char* Target() const {
        for (const Route& route : m_routes) {
            if (Views::Current() == route.from) return route.to;
        }
        return nullptr;
    }

    std::vector<Route> m_routes;
    bool m_nearRegistered = false;
};

STRACE_REGISTER_SCRIPT(FocusTarget)

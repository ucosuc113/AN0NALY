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
    if (parent == "Pantallas") {
        if (name == "Pantalla_Colision") return {{"Room", "Mesa"}, {"Monitores", "Mesa"}};
        if (name.rfind("Monitor", 0) == 0) return {{"Room", "Monitores"}};
        if (name.rfind("Pantalla_Iny", 0) == 0) return {{"Room", "Inyectores"}};
        if (name == "Pantalla_Imanes") return {{"Room", "Imanes"}};
    }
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

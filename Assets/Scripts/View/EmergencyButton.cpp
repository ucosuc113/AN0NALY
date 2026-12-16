// Las piezas clicables de la sala de apagado de emergencia. Port de
// `Proyectos godot/AN0MALY/scripts/emergency_button.gd`.
//
// Todas se comportan igual - se hunden o no, y le dicen a la consola que paso -
// asi que van con el mismo script, y QUE es cada una lo dice el nombre de su
// nodo (en el original era un `@export var action`; un script de este motor no
// lleva campos, ver la nota de `View/PhaseButton.cpp`):
//
//   OpenDoorButton   el boton rojo junto al panel principal. Va en DOS tiempos:
//                    desde la sala, el clic lo ENFOCA (siempre, este bloqueado o
//                    no); ya enfocado, el clic lo aprieta - y eso solo con el
//                    desastre encima. Abre la puerta.
//   CoverLatch       la escotilla de cristal del boton criogenico: se levanta.
//   PurgeButton      el boton azul. Solo con la escotilla levantada y el nucleo
//                    pasado del umbral. Vacia las reservas, en silencio.
//   KeySlot          las tres ranuras de llave: se insertan juntas.
//   SwitchSafety     el switch izquierdo, el de seguridad.
//   SwitchShutdown   el derecho, el apagado forzado. Solo despues del otro.
//
// Un nombre que no esta en la tabla lo dice en el log y deja la pieza apagada,
// en vez de adivinar.
//
// EL BOTON DE APERTURA LATE mientras ya se puede apretar y nadie lo apreto. El
// jugador no tiene forma de saber en que momento se desbloquea, y sin eso se
// queda esperando delante de un boton que ya servia. En el original late el
// contorno de resaltado; este port todavia no tiene resaltado (es de la shell,
// R7), asi que late el propio rojo del boton, en su material por instancia.
//
// Lo que cada accion CAUSA no esta aqui: la consola decide, la sala anima
// (`View/EmergencyRoom.cpp`) y el director lleva la purga y el apagado al
// reactor (`Direction/CrisisDirector.cpp`).

#include "../Services/ViewTravel.h"
#include "../Services/Sfx.h"
#include "../Core/EmergencyConsole.h"
#include "../Data/EmergencyLayout.h"
#include "../Services/GameWorld.h"
#include "../Services/Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Gameplay/Tween.h"
#include "Engine/Rendering/Material.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/Text.h"

#include <cmath>
#include <cstring>
#include <string>

using namespace strace;
using namespace anomaly;
using namespace anomaly::emergency;

namespace {

enum class Action { OpenDoor, LiftCover, Purge, Keys, Switch };

struct Spec {
    const char* node;
    Action action;
    int switchIndex;
    // Desde que vista se usa, y su vista propia si la tiene (el clic desde
    // `usableIn` primero ENFOCA, y recien el siguiente actua).
    const char* usableIn;
    const char* focusView;
    // Hacia donde se hunde al apretarlo (cero = no se hunde). En el mundo: el
    // boton de apertura esta en la pared del fondo (+Z, espejado del original) y
    // se hunde hacia ella; el criogenico esta sobre la mesa y se hunde hacia
    // abajo.
    float press[3];
};

constexpr Spec kSpecs[] = {
    {"OpenDoorButton", Action::OpenDoor, 0, "Room", kViewButton, {0.0f, 0.0f, 1.0f}},
    {"CoverLatch", Action::LiftCover, 0, kViewPanel, "", {0.0f, 0.0f, 0.0f}},
    {"PurgeButton", Action::Purge, 0, kViewPanel, "", {0.0f, -1.0f, 0.0f}},
    {"KeySlot", Action::Keys, 0, kViewPanel, "", {0.0f, 0.0f, 0.0f}},
    {"SwitchSafety", Action::Switch, 0, kViewPanel, "", {0.0f, 0.0f, 0.0f}},
    {"SwitchShutdown", Action::Switch, 1, kViewPanel, "", {0.0f, 0.0f, 0.0f}},
};

const Spec* SpecFor(const std::string& name) {
    for (const Spec& spec : kSpecs) {
        if (name == spec.node) return &spec;
    }
    return nullptr;
}

} // namespace

class EmergencyButton : public IScript, public Interactable {
public:
    void OnStart() override {
        m_model = gameObject->parent;
        m_spec = SpecFor(gameObject->name);
        if (!m_spec || !m_model) {
            Log::Error(L"[r6b] EmergencyButton en '" + Utf8ToWide(gameObject->name) +
                       L"': no se que pieza es (o no tiene malla padre) - queda apagada");
            m_spec = nullptr;
            return;
        }
        for (int i = 0; i < 3; ++i) m_rest[i] = m_model->transform.position[i];
        m_press = 0.0f;
        m_announced = false;
        m_glow = nullptr;
        if (m_spec->action == Action::OpenDoor) {
            m_glow = SceneService::UniqueMaterial(*m_model, kOpenButtonMaterial);
            if (m_glow) m_glowBase = m_glow->emissiveColor;
        }
        GameWorld::Register(gameObject, this);
    }

    void OnDestroy() override {
        GameWorld::Unregister(gameObject);
        if (m_spec && m_model) {
            for (int i = 0; i < 3; ++i) m_model->transform.position[i] = m_rest[i];
        }
    }

    void OnUpdate(float deltaTime) override {
        if (!m_spec) return;
        m_time += deltaTime;
        if (m_pressing) {
            for (int i = 0; i < 3; ++i) {
                m_model->transform.position[i] = m_rest[i] + m_spec->press[i] * kPressDepth * m_press;
            }
        }
        Attention();
    }

    bool InteractEnabled() const override { return m_spec && InView() && Available(); }

    void OnClicked(const RaycastHit&) override {
        if (!InteractEnabled()) return;
        EmergencyConsole& console = GameWorld::Emergency();
        const EmergencyInputs in = GameWorld::EmergencyNow();

        if (m_spec->action == Action::OpenDoor && !Focused()) {
            // Primer clic: la camara se acerca. No se hunde: todavia no se
            // apreto nada.
            view_travel::Go(m_spec->focusView);
            return;
        }
        if (m_spec->press[0] != 0.0f || m_spec->press[1] != 0.0f || m_spec->press[2] != 0.0f) {
            StartCoroutine(PressAnimation(), gameObject);
        }

        switch (m_spec->action) {
            case Action::OpenDoor:
                if (console.Open(in)) {
                    Sfx::Play("panel_button");
                    Log::Info(L"[r6b] boton de apertura apretado");
                }
                break;
            case Action::LiftCover:
                if (console.LiftCover()) {
                    Sfx::Play("cover_slide", -3.0f, 1.2f);
                    Log::Info(L"[r6b] escotilla del boton criogenico levantada");
                }
                break;
            case Action::Purge:
                // Sin cartel, sin aviso: pasa y ya. Lo que pasa lo lleva el
                // director, que es quien lo anota.
                if (console.Purge(in) != PurgeResult::None) {
                    Sfx::Play("panel_button", 2.0f, 0.8f);
                    Sfx::Play("cryo_freeze", -2.0f, 0.9f);
                }
                break;
            case Action::Keys:
                if (console.InsertKeys()) {
                    Sfx::Play("laser_lock", -6.0f, 1.2f);
                    Log::Info(L"[r6b] llaves insertadas");
                }
                break;
            case Action::Switch:
                if (console.Flip(m_spec->switchIndex, in)) Sfx::Play("lever_clack", -2.0f, 0.9f);
                break;
        }
    }

private:
    bool Focused() const { return m_spec->focusView[0] != '\0' && Views::Current() == m_spec->focusView; }

    bool InView() const { return Views::Current() == m_spec->usableIn || Focused(); }

    bool Available() const {
        const EmergencyConsole& console = GameWorld::Emergency();
        switch (m_spec->action) {
            case Action::OpenDoor:
                // Enfocarlo se puede siempre; apretarlo, solo con el desastre
                // encima.
                if (!Focused()) return true;
                return console.CanOpen(GameWorld::EmergencyNow());
            case Action::LiftCover: return console.CanLiftCover();
            case Action::Purge: return console.CanPurge(GameWorld::EmergencyNow());
            case Action::Keys: return console.CanInsertKeys();
            case Action::Switch: return console.CanFlip(m_spec->switchIndex);
        }
        return false;
    }

    // El de apertura late mientras ya se puede apretar y sigue cerrado. El
    // pulso es el del original (0,45 + 0,4 sen(t*5,5)), sobre el emisivo.
    void Attention() {
        if (!m_glow) return;
        const EmergencyConsole& console = GameWorld::Emergency();
        const bool wanted = !console.IsOpen() && console.CanOpen(GameWorld::EmergencyNow());
        if (wanted && !m_announced) {
            m_announced = true;
            Log::Info(L"[r6b] el boton de apertura ya se puede apretar");
        } else if (!wanted) {
            m_announced = false;
        }
        const float k = wanted ? 0.45f + 0.4f * std::sin(m_time * 5.5f) : 0.0f;
        const DirectX::XMFLOAT4& c = m_glow->albedoColor;
        m_glow->emissiveColor = {m_glowBase.x + c.x * k, m_glowBase.y + c.y * k, m_glowBase.z + c.z * k};
    }

    Co PressAnimation() {
        m_pressing = true;
        co_await TweenTo(&m_press, 1.0f, kPressDown).Trans(Transition::Quad).Ease(Easing::Out);
        co_await WaitSeconds(kPressHold);
        co_await TweenTo(&m_press, 0.0f, kPressUp).Trans(Transition::Back).Ease(Easing::Out);
        m_pressing = false;
        for (int i = 0; i < 3; ++i) m_model->transform.position[i] = m_rest[i];
    }

    const Spec* m_spec = nullptr;
    GameObject* m_model = nullptr;
    float m_rest[3] = {0.0f, 0.0f, 0.0f};
    float m_press = 0.0f;
    bool m_pressing = false;
    float m_time = 0.0f;
    bool m_announced = false;
    Material* m_glow = nullptr;
    DirectX::XMFLOAT3 m_glowBase{};
};

STRACE_REGISTER_SCRIPT(EmergencyButton)

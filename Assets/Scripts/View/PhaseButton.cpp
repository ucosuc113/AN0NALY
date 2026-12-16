// El boton de fase del panel (la "bolita"). Port de
// `Proyectos godot/AN0MALY/scripts/phase_button.gd`.
//
// Solo responde cuando ControlPanel dice que es el que toca. Al clicarlo se
// hunde y vuelve, y arranca su fase.
//
// DE DONDE SALE EL NUMERO DE FASE
//
// En Godot era un `@export var phase_index` puesto a mano en la escena. Este
// motor no tiene campos serializados por script todavia, asi que sale del
// nombre del nodo que lleva la malla:
//
//     AnomalyBoton1Bolita          <- el padre: la malla
//       PhaseButton                <- este script
//
// Leer el numero de un nombre no es bonito y no se disimula: si el nodo se
// renombra, esto lo dice en el log y se apaga, en vez de quedarse en la fase 1
// y hacer que dos botones peleen por la misma. El dia que un script pueda
// llevar campos, lo unico que cambia es OnStart.

#include "../Data/PanelTuning.h"
#include "../Services/GameWorld.h"
#include "../Services/Sfx.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Gameplay/Tween.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/Text.h"

#include <string>

using namespace strace;
using namespace anomaly;

namespace {

// El primer digito de un nombre como "AnomalyBoton2Bolita", o 0 si no hay.
int PhaseIndexFromName(const std::string& name) {
    for (const char c : name) {
        if (c >= '1' && c <= '9') return c - '0';
    }
    return 0;
}

// La animacion de apretar: baja, espera, y vuelve con un rebote.
//
// Se mueve el eje Y LOCAL del nodo de la malla. En Godot era
// `basis.y.normalized() * press_depth`, o sea el Y del propio boton; aqui los
// tres botones tienen rotacion cero y cuelgan de un padre sin rotacion, asi que
// el Y local y el del mundo son el mismo. Si algun dia un boton sale inclinado,
// esto es lo que hay que cambiar.
Co PressAnimation(GameObject* model, float restY) {
    using namespace anomaly::tuning;
    co_await TweenTo(&model->transform.position[1], restY - kButtonPressDepth, kButtonPressDown)
        .Trans(Transition::Quad)
        .Ease(Easing::Out);
    co_await WaitSeconds(kButtonPressHold);
    co_await TweenTo(&model->transform.position[1], restY, kButtonPressUp)
        .Trans(Transition::Back)
        .Ease(Easing::Out);
}

} // namespace

class PhaseButton : public IScript, public Interactable {
public:
    void OnStart() override {
        m_model = gameObject->parent;
        if (!m_model) {
            Log::Error(L"[r1] PhaseButton en un objeto sin padre: no hay malla que hundir ni de donde "
                       L"sacar el numero de fase");
            return;
        }
        m_index = PhaseIndexFromName(m_model->name);
        if (m_index < 1 || m_index > tuning::kPhases) {
            Log::Error(L"[r1] PhaseButton bajo '" + Utf8ToWide(m_model->name) +
                       L"': no se pudo leer el numero de fase del nombre - el boton queda apagado");
            m_index = 0;
            return;
        }
        m_restY = m_model->transform.position[1];
        GameWorld::Register(gameObject, this);
        Log::Info(L"[r1] boton de fase " + std::to_wstring(m_index) + L" listo (" +
                  Utf8ToWide(m_model->name) + L")");
    }

    void OnDestroy() override {
        GameWorld::Unregister(gameObject);
        // Devolver la malla a su sitio: las corrutinas mueren con el objeto, y
        // una que muere a mitad de la bajada dejaria el boton hundido para
        // siempre en la escena guardada.
        if (m_model && m_index > 0) m_model->transform.position[1] = m_restY;
    }

    bool InteractEnabled() const override {
        return m_index > 0 && GameWorld::Panel().StateOf(m_index) == ButtonState::Ready;
    }

    void OnClicked(const strace::RaycastHit&) override {
        if (!InteractEnabled()) return;
        Sfx::Play("panel_button");
        StartCoroutine(PressAnimation(m_model, m_restY), gameObject);
        GameWorld::Panel().PressPhase(m_index);
    }

private:
    GameObject* m_model = nullptr;
    int m_index = 0;
    float m_restY = 0.0f;
};

STRACE_REGISTER_SCRIPT(PhaseButton)

#include "GhostFrame.h"
#include "Pointer.h"

#include "Engine/Input/InputService.h"
#include "Engine/Project.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/UI/UiService.h"

#include <vector>

using namespace strace;

namespace anomaly {

namespace {

// Hasta donde llega el rayo del puntero, en metros. La sala entera entra de
// sobra en 6; el numero no esta para limitar el alcance sino para que el
// descarte por caja tire la mitad de la escena antes de mirar un triangulo.
constexpr float kPickDistance = 6.0f;

// Ni el objeto que se esta arrastrando ni el que esta bajo el puntero se
// guardan como `Interactable*`: se guarda su `GameObject*` y el interactuable
// se vuelve a buscar en el registro cada vez. Es una busqueda en un mapa de
// siete entradas, o sea nada, y compra que un script que muere en medio de un
// arrastre - Detener en modo Play, con la palanca agarrada - se lleve su
// entrada del registro y aqui simplemente no se encuentre nada, en vez de
// dejar un puntero a un objeto ya borrado.
struct PointerState {
    GameObject* hovered = nullptr;
    GameObject* draggingNode = nullptr;
    Ray lastRay;
    bool hadRay = false;
};

Interactable* Dragged(const PointerState& state) {
    return state.draggingNode ? GameWorld::Find(state.draggingNode) : nullptr;
}

PointerState& State() {
    static PointerState state;
    return state;
}

void SetHovered(GameObject* node, Interactable* target) {
    PointerState& state = State();
    if (state.hovered == node) return;
    if (Interactable* previous = GameWorld::Find(state.hovered)) previous->OnPointerExit();
    state.hovered = node;
    if (target) target->OnPointerEnter();
}

// El primer acierto del rayo que le interesa al juego.
//
// RaycastAll y no Raycast, y hace falta: entre el ojo y un boton hay geometria
// de verdad que el rayo acierta antes -los cristales de las tapas, el vidrio de
// la ventana- y el motor tiene razon en informarla. Quien decide si se comen el
// clic es el juego, y lo que el juego decide aqui es que no: se recorren los
// aciertos en orden de distancia y gana el primero que resuelve a un
// interactuable.
//
// Que eso no deje apretar un boton tapado no lo arregla esta funcion, y no
// hace falta que lo arregle: un boton tapado esta `Locked` en el panel, asi
// que su interactuable contesta que no.
Interactable* FirstInteractable(const Ray& ray, GameObject*& outNode, RaycastHit& outHit) {
    RaycastOptions options;
    options.maxDistance = kPickDistance;
    options.trianglePrecision = true;

    std::vector<RaycastHit> hits;
    SceneService::RaycastAll(ray, hits, options);

    const auto isInteractable = HasAnyScript(GameWorld::InteractableScripts());
    for (const RaycastHit& hit : hits) {
        // La caja del marco es un dibujo: el raton la atraviesa.
        if (hit.object && hit.object->name == ghost_frame::kName) continue;
        GameObject* node = ResolveInteractable(hit.object, isInteractable);
        if (!node) continue;
        // El motor resuelve un acierto en una malla hacia sus HIJOS (para el
        // interactuable vacio que cuelga de su malla). Pero los monitores
        // cuelgan de la malla de la sala y tienen la suya: sin esto, apuntar a
        // cualquier pared era apuntar al monitor izquierdo.
        if (node != hit.object && node->parent == hit.object && !node->meshPath.empty() &&
            !hit.object->meshPath.empty()) {
            continue;
        }
        Interactable* target = GameWorld::Find(node);
        if (!target) continue;
        outNode = node;
        outHit = hit;
        return target;
    }
    return nullptr;
}

} // namespace

namespace {
bool g_blocked = false;
}

void Pointer::BlockThisFrame() { g_blocked = true; }

void Pointer::Update(const GameObject* camera, float originY, float height) {
    PointerState& state = State();
    state.hadRay = false;
    const bool blocked = g_blocked;
    g_blocked = false;

    InputActions& input = InputService::Actions();
    const bool held = input.CurrentFrame().MouseButtonDown(MouseButton::Left);

    // Soltar el arrastre no depende de que el cursor siga dentro ni de que
    // haya camara: si el boton ya no esta apretado, la palanca encaja. Sin
    // esto, sacar el raton del panel con el boton apretado dejaria una palanca
    // pegada al puntero para siempre.
    if (state.draggingNode && !held) {
        if (Interactable* dragged = Dragged(state)) dragged->OnDragEnd();
        state.draggingNode = nullptr;
    }

    if (!camera || !camera->camera || !SceneService::HasScene()) {
        SetHovered(nullptr, nullptr);
        return;
    }
    if ((blocked || !input.CursorInside()) && !state.draggingNode) {
        SetHovered(nullptr, nullptr);
        return;
    }

    const float w = UiService::Width();
    const float h = height > 0.0f ? height : UiService::Height() - originY;
    if (w <= 0.0f || h <= 0.0f) return;

    // El cursor, en coordenadas DE ESE RECTANGULO. Es el `pos - pane_top()` del
    // original, y es la mitad de lo que hace que un clic en la franja acierte:
    // la otra mitad es que la matriz de abajo sea la de esa camara.
    const float cursorX = input.CursorX();
    const float cursorY = input.CursorY() - originY;

    // La MISMA matriz con la que se dibujo el viewport. Ver el comentario de
    // ScreenPointToRay: si no es la misma, el clic agarra lo de al lado y
    // parece un problema de precision.
    const DirectX::XMMATRIX viewProj = ComputeGameCameraView(*camera) *
                                       ComputeGameCameraProjection(*camera->camera, ProjectType::Project3D,
                                                                   w / h);

    Ray ray;
    if (!ScreenPointToRay(cursorX, cursorY, w, h, viewProj, ray)) return;
    state.lastRay = ray;
    state.hadRay = true;

    // Con un arrastre en curso no hay hover ni picking: el puntero es del que
    // lo agarro hasta que lo suelte.
    if (state.draggingNode) {
        if (Interactable* dragged = Dragged(state)) {
            dragged->OnDrag(ray);
        } else {
            state.draggingNode = nullptr; // se murio con el arrastre agarrado
        }
        return;
    }

    GameObject* node = nullptr;
    RaycastHit hit{};
    Interactable* target = FirstInteractable(ray, node, hit);
    if (target && !target->InteractEnabled()) {
        // Apagado: sigue tapando el rayo (por eso no se busca detras), pero no
        // se ilumina ni responde.
        target = nullptr;
        node = nullptr;
    }
    SetHovered(node, target);
    if (!target) return;

    // El acierto de ESTE frame, antes del clic: una pantalla necesita saber que
    // texel tiene debajo para iluminar el boton correcto, y tiene que saberlo
    // tambien en el frame en que se hace clic.
    target->OnPointerOver(hit);

    if (input.Pressed("pointer_click")) {
        if (target->OnDragStart(hit)) {
            state.draggingNode = node;
        } else {
            target->OnClicked(hit);
        }
        return;
    }

    const float wheel = input.WheelDelta();
    if (wheel != 0.0f) target->OnWheel(wheel > 0.0f ? 1 : -1);
}

void Pointer::Clear() {
    PointerState& state = State();
    if (state.draggingNode) {
        if (Interactable* dragged = Dragged(state)) dragged->OnDragEnd();
        state.draggingNode = nullptr;
    }
    SetHovered(nullptr, nullptr);
    state.hadRay = false;
}

GameObject* Pointer::Hovered() { return State().hovered; }
bool Pointer::Dragging() { return State().draggingNode != nullptr; }
const Ray& Pointer::LastRay() { return State().lastRay; }
bool Pointer::HadRay() { return State().hadRay; }

} // namespace anomaly

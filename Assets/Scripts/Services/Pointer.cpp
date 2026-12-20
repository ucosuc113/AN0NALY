#include "GhostFrame.h"
#include "Pointer.h"

#include "Engine/Input/InputService.h"
#include "Engine/Project.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/UI/UiService.h"

#include <vector>
#include <cmath>

using namespace strace;

namespace anomaly {

namespace {
constexpr float kPickDistance = 12.0f;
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
Interactable* FirstInteractable(const Ray& ray, GameObject*& outNode, RaycastHit& outHit, bool precise = true) {
    RaycastOptions options;
    options.maxDistance = kPickDistance;
    options.trianglePrecision = precise;

    std::vector<RaycastHit> hits;
    SceneService::RaycastAll(ray, hits, options);

    const auto isInteractable = HasAnyScript(GameWorld::InteractableScripts());
    for (const RaycastHit& hit : hits) {
        // La caja del marco es un dibujo: el raton la atraviesa.
        if (hit.object && (hit.object->name == ghost_frame::kName || hit.object->name == ghost_frame::kGuideName)) continue;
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

}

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

    const float cursorX = input.CursorX();
    const float cursorY = input.CursorY() - originY;

    const DirectX::XMMATRIX viewProj = ComputeGameCameraView(*camera) *
                                       ComputeGameCameraProjection(*camera->camera, ProjectType::Project3D,
                                                                   w / h);

    Ray ray;
    if (!ScreenPointToRay(cursorX, cursorY, w, h, viewProj, ray)) return;
    state.lastRay = ray;
    state.hadRay = true;


    if (state.draggingNode) {
        if (Interactable* dragged = Dragged(state)) {
            dragged->OnDrag(ray);
        } else {
            state.draggingNode = nullptr;
        }
        return;
    }

    GameObject* node = nullptr;
    RaycastHit hit{};
    static float s_lastX = -1.0e9f;
    static float s_lastY = -1.0e9f;
    static int s_since = 1000;
    static GameObject* s_node = nullptr;
    static RaycastHit s_hit{};
    Interactable* target = nullptr;
    const bool still = std::fabs(cursorX - s_lastX) < 0.5f && std::fabs(cursorY - s_lastY) < 0.5f && s_since < 12;
    if (still && (!s_node || GameWorld::Find(s_node))) {
        ++s_since;
        node = s_node;
        hit = s_hit;
        target = node ? GameWorld::Find(node) : nullptr;
    } else {
        target = FirstInteractable(ray, node, hit);
        if (!target) {
            static const float kRings[] = {5.0f, 10.0f};
            static const float kDirs[][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {0.7f, 0.7f}, {-0.7f, 0.7f}, {0.7f, -0.7f}, {-0.7f, -0.7f}};
            for (const float radius : kRings) {
                for (const auto& dir : kDirs) {
                    Ray near;
                    if (!ScreenPointToRay(cursorX + dir[0] * radius, cursorY + dir[1] * radius, w, h, viewProj, near)) continue;
                    GameObject* nearNode = nullptr;
                    RaycastHit nearHit{};
                    Interactable* found = FirstInteractable(near, nearNode, nearHit, false);
                    if (found && found->InteractEnabled()) {
                        target = found;
                        node = nearNode;
                        hit = nearHit;
                        break;
                    }
                }
                if (target) break;
            }
        }
        s_lastX = cursorX;
        s_lastY = cursorY;
        s_since = 0;
        s_node = node;
        s_hit = hit;
    }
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

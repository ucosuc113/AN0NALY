// La sala de apagado de emergencia: el cuartito detras de la puerta corrediza.
// Port de la mitad que se VE de `Proyectos godot/AN0MALY/scripts/emergency_room.gd`.
//
// Va en el nodo `MapAnomalyPlayerRoom/EmergencyRoom`, padre de todas sus piezas.
// En el original era un nodo aparte (`EmergencyCtl`) que recibia cada pieza por
// NodePath; aqui las encuentra por el nombre de sus hijos (ver
// `Data/EmergencyLayout.h`).
//
// ESTE SCRIPT NO DECIDE NADA. Que se puede tocar y cuando lo dice
// `Core/EmergencyConsole`, y lo cambian los botones (`View/EmergencyButton.cpp`).
// La sala mira la consola cada frame y anima lo que encuentre cambiado: la
// puerta sube cuando la consola dice abierta, un switch gira cuando la cuenta de
// switches crece, la escotilla se levanta cuando dice levantada. Mira y no
// escucha por lo de siempre (ver `Direction/GameRoot.cpp`): un evento conectado
// en OnStart se pierde o no segun quien arranque primero.
//
// LAS VISTAS EXISTEN DESDE EL PRIMER SEGUNDO, este o no abierta la sala:
//
//   EmergencyButton  el boton de apertura, junto al panel principal. Se lo puede
//                    enfocar siempre; apretarlo, solo con el desastre encima.
//   Emergency        la sala entera. Con la puerta cerrada se la ve igual: el
//                    cristal de la puerta es transparente y se adivina la consola
//                    apagada del otro lado.
//   EmergencyPanel   la consola de cerca (llaves, switches, boton criogenico).
//                    BACK vuelve a Emergency, no a la sala principal.
//
// Los tres monitores registran cada uno la suya (`View/EmergencyScreen.cpp`), a
// escala 1:1: encuadrados juntos no se leen.
//
// Se registran calculadas y no como marcadores en la escena porque son ENCUADRES
// de piezas ("la consola, con este margen, desde arriba"), igual que los planos
// de las cinematicas de la fase 2: un marcador horneado deja de encuadrar el dia
// que alguien mueve la mesa cinco centimetros. Y se registran en el primer
// frame, no en OnStart: `GameRoot` vacia las vistas registradas al empezar una
// partida, y el orden entre los dos OnStart no esta definido.
//
// LOS GIROS VAN SOBRE EL CENTRO DE CADA PIEZA, NO SOBRE SU NODO. Las mallas de
// esta sala vienen del convertidor con el nodo en el origen y la geometria a
// metro y medio de el, asi que girar el nodo haria orbitar el switch alrededor
// del centro de la sala. Se gira alrededor del centro de su caja (la escotilla,
// de su borde: es una bisagra), que es lo que hace el original con
// `Transform3D(rot, pivot - rot * pivot) * start`.

#include "../Services/Sfx.h"
#include "../Core/EmergencyConsole.h"
#include "../Data/EmergencyLayout.h"
#include "../Services/GameWorld.h"
#include "../Services/MeshPoints.h"
#include "../Services/Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Gameplay/Tween.h"
#include "Engine/Rendering/Material.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/Text.h"
#include "Engine/UI/UiService.h"

#include <DirectXMath.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;
using namespace anomaly::emergency;

namespace {

constexpr float kToRadians = 0.0174532925f;

DirectX::XMFLOAT3 Vec(const float (&v)[3]) { return {v[0], v[1], v[2]}; }

// Un tween suelto, para lanzarlo y no esperarlo.
Co Animate(float* value, float to, float seconds, Transition trans, Easing ease) {
    co_await TweenTo(value, to, seconds).Trans(trans).Ease(ease);
}

// Una pieza que gira sobre un eje del mundo que pasa por `pivot`. Se guarda como
// estaba al arrancar y se recalcula entera cada frame desde ahi: acumular giros
// frame a frame la iria corriendo de a poco.
struct Pivoted {
    GameObject* node = nullptr;
    float startLocal[3] = {0.0f, 0.0f, 0.0f};
    DirectX::XMFLOAT3 startWorld{};
    DirectX::XMFLOAT3 pivot{};
    float degrees = 0.0f; // cuanto gira al llegar a 1
    float t = 0.0f;       // 0..1, lo mueve el tween

    void Capture(GameObject* n, const DirectX::XMFLOAT3& p, float deg) {
        node = n;
        if (!node) return;
        for (int i = 0; i < 3; ++i) startLocal[i] = node->transform.position[i];
        startWorld = ComputeWorldPosition(*node);
        pivot = p;
        degrees = deg;
        t = 0.0f;
    }

    // Solo alrededor de Z, que es lo unico que gira en esta sala (ver
    // EmergencyLayout.h). El nodo arranca sin rotacion y su padre solo esta
    // trasladado, asi que el giro del mundo es el giro local, y el corrimiento
    // del origen se suma tal cual a la posicion local.
    void Apply() const {
        if (!node) return;
        const float a = degrees * t;
        const DirectX::XMMATRIX r = DirectX::XMMatrixRotationZ(a * kToRadians);
        const DirectX::XMVECTOR p = DirectX::XMLoadFloat3(&pivot);
        const DirectX::XMVECTOR w0 = DirectX::XMLoadFloat3(&startWorld);
        const DirectX::XMVECTOR w1 =
            DirectX::XMVectorAdd(p, DirectX::XMVector3TransformNormal(DirectX::XMVectorSubtract(w0, p), r));
        DirectX::XMFLOAT3 shift{};
        DirectX::XMStoreFloat3(&shift, DirectX::XMVectorSubtract(w1, w0));
        node->transform.position[0] = startLocal[0] + shift.x;
        node->transform.position[1] = startLocal[1] + shift.y;
        node->transform.position[2] = startLocal[2] + shift.z;
        node->transform.rotation[2] = a;
    }

    void Restore() {
        t = 0.0f;
        Apply();
    }
};

} // namespace

class EmergencyRoom : public IScript {
public:
    void OnStart() override {
        m_door = Child(kDoor);
        m_cover = Child(kCover);
        m_keyLights = Child(kKeyLights);
        m_lights.clear();
        for (const char* name : kLights) {
            if (GameObject* light = Child(name); light && light->light) m_lights.push_back(light);
        }

        if (m_door) m_doorRestY = m_door->transform.position[1];

        // Los switches giran sobre el centro de su caja; la escotilla sobre su
        // borde -X, donde esta la bisagra.
        for (int i = 0; i < EmergencyConsole::kSwitches; ++i) {
            GameObject* sw = Child(kSwitches[i]);
            DirectX::XMFLOAT3 lo{}, hi{};
            if (sw && SubtreeBoundsWorld(*sw, lo, hi)) {
                m_switches[i].Capture(sw, {(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f},
                                      kSwitchDegrees);
            }
        }
        {
            DirectX::XMFLOAT3 lo{}, hi{};
            if (m_cover && SubtreeBoundsWorld(*m_cover, lo, hi)) {
                m_hatch.Capture(m_cover, {lo.x, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f}, kCoverDegrees);
            }
        }

        // Las luces arrancan apagadas y ya del color de la emergencia: lo unico
        // que cambia al abrir es cuanto dan.
        m_lightK = 0.0f;
        for (GameObject* light : m_lights) {
            light->light->color = Vec(kLightColor);
            light->light->intensity = 0.0f;
        }

        // Las lentes de las cinco luces de estado. Copias POR INSTANCIA: las
        // tres de las llaves y las de los dos switches comparten material en el
        // modelo, y cada una tiene que poder estar de su color.
        m_lamps.clear();
        if (m_keyLights) m_lamps.push_back({SceneService::UniqueMaterial(*m_keyLights, kLampMaterial), -1});
        for (int i = 0; i < EmergencyConsole::kSwitches; ++i) {
            if (GameObject* lamp = Child(kSwitchLights[i])) {
                m_lamps.push_back({SceneService::UniqueMaterial(*lamp, kLampMaterial), i});
            }
        }

        m_viewsPending = true;
        m_opened = false;
        m_turned = 0;
        m_lifted = false;

        int missing = 0;
        for (const char* name : {kDoor, kTable, kOpenButton, kPurgeButton, kCover, kKeySlot, kKeyLights,
                                 kSwitches[0], kSwitches[1], kSwitchLights[0], kSwitchLights[1]}) {
            if (!Child(name)) {
                ++missing;
                Log::Warn(L"[r6b] sala de emergencia: no esta la pieza '" + Utf8ToWide(name) + L"'");
            }
        }
        Log::Info(L"[r6b] sala de emergencia lista: " + std::to_wstring(m_lights.size()) + L" luces, " +
                  std::to_wstring(m_lamps.size()) + L" luces de estado" +
                  (missing ? L", FALTAN " + std::to_wstring(missing) + L" piezas" : std::wstring()));
    }

    void OnUpdate(float) override {
        if (m_viewsPending) RegisterViews();

        const EmergencyConsole& console = GameWorld::Emergency();
        if (console.IsOpen() && !m_opened) {
            m_opened = true;
            StartCoroutine(OpenSequence(), gameObject);
        }
        while (m_turned < console.SwitchesOn() && m_turned < EmergencyConsole::kSwitches) {
            StartCoroutine(Animate(&m_switches[m_turned].t, 1.0f, kSwitchSeconds, Transition::Back,
                                   Easing::Out),
                           gameObject);
            Log::Info(L"[r6b] switch " + std::to_wstring(m_turned + 1) + L" en posicion");
            ++m_turned;
        }
        if (console.CoverLifted() && !m_lifted) {
            m_lifted = true;
            StartCoroutine(Animate(&m_hatch.t, 1.0f, kCoverSeconds, Transition::Back, Easing::Out), gameObject);
        }

        for (const Pivoted& p : m_switches) p.Apply();
        m_hatch.Apply();
        for (GameObject* light : m_lights) light->light->intensity = kLightEnergy * m_lightK;
        RefreshLamps(console);
    }

    void OnDestroy() override {
        // Todo a como estaba. Las corrutinas mueren con el objeto, y una que
        // muere a mitad de camino dejaria la puerta a medio subir.
        if (m_door) m_door->transform.position[1] = m_doorRestY;
        for (Pivoted& p : m_switches) p.Restore();
        m_hatch.Restore();
        for (GameObject* light : m_lights) light->light->intensity = 0.0f;
    }

private:
    struct LampSlot {
        Material* material = nullptr;
        int switchIndex = -1; // -1 = las de las llaves
    };

    GameObject* Child(const char* name) const {
        for (const auto& child : gameObject->children) {
            if (child && child->name == name) return child.get();
        }
        return nullptr;
    }

    // --- La apertura --------------------------------------------------------

    Co OpenSequence() {
        Log::Info(L"[r6b] la sala de emergencia se abre");
        Sfx::Play("breaker_off", -2.0f, 0.7f);
        Sfx::Play("lights_on", -8.0f);
        DirectX::XMFLOAT3 lo{}, hi{};
        if (m_door && SubtreeBoundsWorld(*m_door, lo, hi)) {
            const float lift = (hi.y - lo.y) * kDoorLiftMargin;
            Sfx::Play("cover_slide", 0.0f, 0.6f);
            StartCoroutine(Animate(&m_door->transform.position[1], m_doorRestY + lift, kDoorSeconds,
                                   Transition::Cubic, Easing::InOut),
                           gameObject);
        }
        StartCoroutine(LightsOn(), gameObject);

        // La camara entra cuando la puerta va por la mitad: antes, la consola
        // todavia esta detras del cristal.
        co_await WaitSeconds(kDoorSeconds * 0.55f);
        Views::GoTo(kViewRoom);
    }

    // Las luces entran a tirones, como los tubos de la sala.
    Co LightsOn() {
        for (float step : kLightSteps) {
            co_await TweenTo(&m_lightK, step, kLightStepSeconds);
            co_await WaitSeconds(kLightStepGap);
        }
    }

    // --- Las luces de estado --------------------------------------------------

    void RefreshLamps(const EmergencyConsole& console) {
        for (LampSlot& slot : m_lamps) {
            if (!slot.material) continue;
            const Lamp lamp = slot.switchIndex < 0 ? console.KeyLamp() : console.SwitchLamp(slot.switchIndex);
            const float* c = lamp == Lamp::Active ? kLampActive : lamp == Lamp::Ready ? kLampReady : kLampBlocked;
            slot.material->albedoColor = {c[0], c[1], c[2], 1.0f};
            // Emisivo del mismo color: una lente encendida no la ilumina la sala,
            // brilla. Sin esto, con la sala a oscuras las cinco se ven negras.
            slot.material->emissiveColor = {c[0], c[1], c[2]};
        }
    }

    // --- Las vistas -----------------------------------------------------------

    void RegisterViews() {
        const GameObject* camera = FindActiveCamera(SceneService::Roots());
        if (!camera || !camera->camera) return; // al frame siguiente
        m_viewsPending = false;

        const float w = UiService::Width();
        const float h = UiService::Height();
        const float aspect = (w > 0.0f && h > 0.0f) ? w / h : 16.0f / 9.0f;
        const float tanHalf = std::tan(camera->camera->fovYDegrees * 0.5f * kToRadians);

        FrameView(kViewRoom, {kTable, kMonitorUp, kMonitorLeft, kMonitorRight, kSwitches[0], kSwitches[1],
                              kPurgeButton, kKeyLights},
                  Vec(kRoomForward), kRoomMargin, aspect, tanHalf, "");
        FrameView(kViewButton, {kOpenButton}, Vec(kButtonForward), kButtonMargin, aspect, tanHalf, "");
        FrameView(kViewPanel, {kSwitches[0], kSwitches[1], kPurgeButton, kCover, kKeyLights, kKeySlot},
                  Vec(kPanelForward), kPanelMargin, aspect, tanHalf, kViewRoom);
    }

    // Encuadra la caja de unas piezas mirando hacia `forward` (de la camara al
    // objeto). Es `_frame_view` del original: lo que tiene que entrar se mide
    // sobre los ejes de la propia camara, asi que sirve para cualquier
    // orientacion, y la distancia es la que deja eso dentro del campo de vision
    // vertical con el margen pedido, mas media profundidad de la caja.
    void FrameView(const char* view, std::initializer_list<const char*> parts, DirectX::XMFLOAT3 forward,
                   float margin, float aspect, float tanHalf, const char* parent) {
        DirectX::XMFLOAT3 lo{}, hi{};
        bool any = false;
        for (const char* name : parts) {
            GameObject* part = Child(name);
            DirectX::XMFLOAT3 plo{}, phi{};
            if (!part || !SubtreeBoundsWorld(*part, plo, phi)) continue;
            if (!any) {
                lo = plo;
                hi = phi;
                any = true;
                continue;
            }
            lo = {std::min(lo.x, plo.x), std::min(lo.y, plo.y), std::min(lo.z, plo.z)};
            hi = {std::max(hi.x, phi.x), std::max(hi.y, phi.y), std::max(hi.z, phi.z)};
        }
        if (!any) {
            Log::Warn(L"[r6b] no se pudo encuadrar la vista '" + Utf8ToWide(view) + L"'");
            return;
        }

        using namespace DirectX;
        const XMVECTOR f = XMVector3Normalize(XMLoadFloat3(&forward));
        const XMVECTOR up = std::fabs(XMVectorGetY(f)) < 0.99f ? XMVectorSet(0, 1, 0, 0) : XMVectorSet(0, 0, 1, 0);
        const XMVECTOR x = XMVector3Normalize(XMVector3Cross(up, f));
        const XMVECTOR y = XMVector3Cross(f, x);
        const XMVECTOR size = XMVectorSet(hi.x - lo.x, hi.y - lo.y, hi.z - lo.z, 0.0f);
        // Cuanto mide la caja vista sobre cada eje de la camara: el ancho de la
        // caja proyectado, sin signo.
        auto extent = [&](XMVECTOR axis) { return XMVectorGetX(XMVector3Dot(size, XMVectorAbs(axis))) * 0.5f; };
        const float halfX = extent(x), halfY = extent(y), depth = extent(f);
        const float need = std::max(halfY, halfX / aspect);
        const float dist = need * margin / tanHalf + depth;

        const XMFLOAT3 center{(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f};
        XMFLOAT3 eye{};
        XMStoreFloat3(&eye, XMVectorSubtract(XMLoadFloat3(&center), XMVectorScale(f, dist)));
        Views::Register(view, eye, center, parent);
    }

    GameObject* m_door = nullptr;
    GameObject* m_cover = nullptr;
    GameObject* m_keyLights = nullptr;
    std::vector<GameObject*> m_lights;
    std::vector<LampSlot> m_lamps;
    Pivoted m_switches[EmergencyConsole::kSwitches];
    Pivoted m_hatch;

    float m_doorRestY = 0.0f;
    float m_lightK = 0.0f;
    bool m_viewsPending = true;
    bool m_opened = false;
    int m_turned = 0;
    bool m_lifted = false;
};

STRACE_REGISTER_SCRIPT(EmergencyRoom)

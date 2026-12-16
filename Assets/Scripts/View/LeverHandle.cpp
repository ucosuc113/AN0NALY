// El mango de una palanca deslizante (5 niveles). Port de
// `Proyectos godot/AN0MALY/scripts/lever_handle.gd`.
//
//   arrastre -> el mango sigue al puntero sobre el riel; en cada muesca el
//               nivel cambia en vivo; en los extremos se resiste como una goma.
//   soltar   -> encaja en el nivel mas cercano con un rebote.
//   rueda    -> sube / baja un nivel.
//
// EL RIEL SALE DE LA PLACA, IGUAL QUE EN GODOT
//
// La placa (`AnomalyPalanca...`) trae los numeros 1..5 como submallas con esos
// mismos nombres de material - se puede ver con `strace mesh info`. El riel es
// la linea que va del centro de la submalla "1" al de la "5", y la distancia
// entre muescas es su largo entre cuatro.
//
// Sacarlo de ahi y no ponerlo como constante es lo que hace que mover la placa
// en el editor mueva tambien el recorrido del mango. Un numero fijo se
// desincroniza la primera vez que alguien toca el modelo, y el sintoma seria
// que el nivel 5 queda corrido del "5" dibujado - que se ve como un error de
// arte y no lo es.
//
// QUE PALANCA ES CADA UNA
//
// Como en PhaseButton: sin campos serializados por script, sale del nombre del
// nodo padre. La tabla de abajo es la misma que main.tscn tenia cableada a
// mano, y esta escrita entera en vez de deducida de un sufijo porque los
// nombres que salieron del convertidor no son regulares - la cuarta palanca se
// llama "...RefroVentilador2" y es la del refrigerante, no la de ventiladores.

#include "../Data/PanelLayout.h"
#include "../Data/PanelTuning.h"
#include "../Services/GameWorld.h"
#include "../Services/Sfx.h"
#include "../Services/MeshPoints.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Tween.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/Text.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace strace;
using namespace anomaly;

namespace {

using anomaly::layout::LeverNodes;

const GameObject* SiblingNamed(const GameObject& node, const std::string& name) {
    const GameObject* parent = node.parent;
    if (!parent) return nullptr;
    for (const auto& child : parent->children) {
        if (child && child->name == name) return child.get();
    }
    return nullptr;
}

float Dot(const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

} // namespace

class LeverHandle : public IScript, public Interactable {
public:
    void OnStart() override {
        m_model = gameObject->parent;
        if (!m_model) {
            Log::Error(L"[r1] LeverHandle en un objeto sin padre: no hay mango que mover");
            return;
        }
        const LeverNodes* binding = layout::LeverByModel(m_model->name);
        if (!binding) {
            Log::Error(L"[r1] LeverHandle bajo '" + Utf8ToWide(m_model->name) +
                       L"': ese nombre no esta en la tabla de palancas - queda apagada");
            return;
        }
        m_lever = binding->lever;
        m_bound = true;

        m_restLocal[0] = m_model->transform.position[0];
        m_restLocal[1] = m_model->transform.position[1];
        m_restLocal[2] = m_model->transform.position[2];

        m_railRestWorld = ComputeWorldPosition(*m_model);
        if (!MeshCenterWorld(*m_model, m_railOrigin)) {
            Log::Error(L"[r1] palanca " + Utf8ToWide(LeverName(m_lever)) +
                       L": el mango no tiene malla resuelta, el riel no se puede medir");
            m_bound = false;
            return;
        }
        ResolveRail(binding->plate);

        m_shown = static_cast<float>(GameWorld::Panel().Level(m_lever));
        m_goal = m_shown;
        m_lastDetent = static_cast<int>(m_shown);
        ApplyPosition();

        GameWorld::Register(gameObject, this);
        Log::Info(L"[r1] palanca " + Utf8ToWide(LeverName(m_lever)) + L" lista: paso " +
                  std::to_wstring(m_step) + L" m, eje (" + std::to_wstring(m_axis.x) + L", " +
                  std::to_wstring(m_axis.y) + L", " + std::to_wstring(m_axis.z) + L")");
    }

    void OnDestroy() override {
        GameWorld::Unregister(gameObject);
        if (m_model && m_bound) {
            m_model->transform.position[0] = m_restLocal[0];
            m_model->transform.position[1] = m_restLocal[1];
            m_model->transform.position[2] = m_restLocal[2];
        }
    }

    void OnUpdate(float deltaTime) override {
        if (!m_bound) return;

        // El nivel puede cambiar desde otro lado (una cinematica, un guardado):
        // si no se esta arrastrando, el mango lo sigue.
        const int level = GameWorld::Panel().Level(m_lever);
        if (!m_dragging && level != m_lastDetent) SnapTo(level);

        // El orden importa. La primera version preguntaba PRIMERO si el mango
        // ya estaba donde queria y se salia si si - y eso rompia el encaje: al
        // arrancar un SnapTo, `m_shown` y `m_goal` valen los dos 1, asi que se
        // salia antes de correr un solo paso y la palanca no se movia NUNCA.
        // No fallaba en ninguna prueba del dominio, porque el dominio si
        // cambiaba de nivel; lo destapo mirar la malla.
        if (m_dragging) {
            // Seguimiento exponencial, no lineal: asi el mango se pega al
            // puntero igual con 30 o con 300 FPS.
            m_shown += (m_goal - m_shown) * (1.0f - std::exp(-tuning::kLeverFollowSpeed * deltaTime));
            const int detent = std::clamp(static_cast<int>(std::lround(m_shown)), tuning::kLevelMin,
                                          tuning::kLevelMax);
            if (detent != m_lastDetent) {
                // Muescas: cada nivel que se cruza suena y cambia en vivo.
                Sfx::Play("lever_tick", 0.0f, Sfx::Rand(0.95f, 1.08f));
                SetLevel(detent);
            }
        } else if (m_snapping) {
            // Fuera del arrastre el que manda es el encaje, y su curva la lleva
            // SnapStep: un tween del motor sobre m_goal no se puede usar aqui
            // porque m_goal tambien lo escribe el arrastre, y las dos cosas
            // peleando por el mismo float es un mango que tiembla.
            SnapStep(deltaTime);
        } else {
            if (std::fabs(m_shown - m_goal) < 1e-5f) return; // quieto: no tocar el transform
            m_shown = m_goal;
        }
        ApplyPosition();
    }

    bool InteractEnabled() const override { return m_bound && !GameWorld::Panel().LeversLocked(); }

    bool OnDragStart(const strace::RaycastHit& hit) override {
        if (!InteractEnabled()) return false;
        m_dragging = true;
        m_snapping = false;
        // Donde se agarro, en niveles, respecto a donde esta el mango. Sin
        // esto el mango salta para centrarse bajo el puntero en cuanto se lo
        // toca, que se siente como si se hubiera movido solo.
        m_grab = LevelAt(hit.point) - m_shown;
        Sfx::Play("lever_tick", -8.0f, 0.8f);
        return true;
    }

    void OnDrag(const Ray& ray) override {
        if (!m_dragging) return;
        const DirectX::XMFLOAT3 p = ClosestOnRail(ray);
        float target = LevelAt(p) - m_grab;
        // Goma: pasado el extremo, avanza cada vez menos.
        const float over = tuning::kLeverOverdrag;
        if (target < static_cast<float>(tuning::kLevelMin)) {
            const float past = static_cast<float>(tuning::kLevelMin) - target;
            target = static_cast<float>(tuning::kLevelMin) - over * (1.0f - std::exp(-past / over));
        } else if (target > static_cast<float>(tuning::kLevelMax)) {
            const float past = target - static_cast<float>(tuning::kLevelMax);
            target = static_cast<float>(tuning::kLevelMax) + over * (1.0f - std::exp(-past / over));
        }
        m_goal = target;
    }

    void OnDragEnd() override {
        if (!m_dragging) return;
        m_dragging = false;
        SnapTo(std::clamp(static_cast<int>(std::lround(m_goal)), tuning::kLevelMin, tuning::kLevelMax));
    }

    void OnWheel(int direction) override {
        if (!InteractEnabled() || m_dragging) return;
        const int from = std::clamp(static_cast<int>(std::lround(m_goal)), tuning::kLevelMin,
                                    tuning::kLevelMax);
        const int to = std::clamp(from + direction, tuning::kLevelMin, tuning::kLevelMax);
        if (to != from) SnapTo(to);
    }

    // Para R1Check: que el riel se haya podido medir de verdad.
    float StepMeters() const { return m_step; }
    bool Bound() const { return m_bound; }
    Lever Which() const { return m_lever; }

private:
    void ResolveRail(const char* plateName) {
        const GameObject* plate = SiblingNamed(*m_model, plateName);
        DirectX::XMFLOAT3 first{}, last{};
        if (plate && SubmeshCenterWorld(*plate, "1", first) && SubmeshCenterWorld(*plate, "5", last)) {
            DirectX::XMFLOAT3 rail{last.x - first.x, 0.0f, last.z - first.z};
            // Solo el recorrido horizontal: la altura del mango no cambia.
            const float length = std::sqrt(rail.x * rail.x + rail.z * rail.z);
            if (length > 0.001f) {
                m_axis = {rail.x / length, 0.0f, rail.z / length};
                m_step = length / static_cast<float>(tuning::kLevelMax - tuning::kLevelMin);
                return;
            }
        }
        Log::Warn(L"[r1] palanca " + Utf8ToWide(LeverName(m_lever)) + L": no se encontro el riel en '" +
                     Utf8ToWide(plateName) + L"' (submallas \"1\" y \"5\") - se usa el paso por defecto");
        m_axis = {1.0f, 0.0f, 0.0f};
        m_step = tuning::kLeverFallbackStep;
    }

    void SetLevel(int level) {
        m_lastDetent = level;
        GameWorld::Panel().SetLevel(m_lever, level);
    }

    void SnapTo(int level) {
        m_snapFrom = m_goal;
        m_snapTo = static_cast<float>(level);
        m_snapT = 0.0f;
        m_snapping = true;
        Sfx::Play("lever_clack");
        SetLevel(level);
    }

    // El encaje: 0.18 s con rebote, igual que el tween de Godot.
    void SnapStep(float deltaTime) {
        m_snapT += deltaTime / tuning::kLeverSnapSeconds;
        if (m_snapT >= 1.0f) {
            m_snapT = 1.0f;
            m_snapping = false;
        }
        m_goal = m_snapFrom + (m_snapTo - m_snapFrom) * EaseValue(Transition::Back, Easing::Out, m_snapT);
        m_shown = m_goal;
    }

    // Nivel continuo de un punto del mundo, proyectado sobre el riel.
    float LevelAt(const DirectX::XMFLOAT3& p) const {
        const DirectX::XMFLOAT3 d{p.x - m_railOrigin.x, p.y - m_railOrigin.y, p.z - m_railOrigin.z};
        return static_cast<float>(tuning::kLevelMin) + Dot(d, m_axis) / m_step;
    }

    // Punto del riel mas cercano al rayo del puntero. Es la distancia minima
    // entre dos rectas; con el eje y la direccion del rayo ambos unitarios, el
    // denominador es 1 - cos^2 del angulo entre las dos.
    DirectX::XMFLOAT3 ClosestOnRail(const Ray& ray) const {
        const DirectX::XMFLOAT3 w{m_railOrigin.x - ray.origin.x, m_railOrigin.y - ray.origin.y,
                                  m_railOrigin.z - ray.origin.z};
        const float b = Dot(m_axis, ray.direction);
        const float d = Dot(m_axis, w);
        const float e = Dot(ray.direction, w);
        const float denom = 1.0f - b * b;
        // Casi paralelos: mirar el riel de canto no da un punto util, y la
        // division explotaria. Se deja el mango donde esta.
        if (std::fabs(denom) < 1e-6f) return m_railOrigin;
        const float s = (b * e - d) / denom;
        return {m_railOrigin.x + m_axis.x * s, m_railOrigin.y + m_axis.y * s,
                m_railOrigin.z + m_axis.z * s};
    }

    // El desplazamiento es una direccion del MUNDO y la posicion del nodo es
    // LOCAL, asi que se pasa por la inversa de la matriz del padre. Con los
    // padres que tiene esta escena (sin rotacion ni escala) sumar y restar
    // daria lo mismo, pero eso es una propiedad de la escena de hoy y no del
    // codigo: el dia que alguien rote el panel entero, esto sigue bien.
    void ApplyPosition() {
        const float offset = (m_shown - static_cast<float>(tuning::kLevelMin)) * m_step;
        const DirectX::XMFLOAT3 world{m_railRestWorld.x + m_axis.x * offset,
                                      m_railRestWorld.y + m_axis.y * offset,
                                      m_railRestWorld.z + m_axis.z * offset};
        if (!m_model->parent) {
            m_model->transform.position[0] = world.x;
            m_model->transform.position[1] = world.y;
            m_model->transform.position[2] = world.z;
            return;
        }
        const DirectX::XMMATRIX parentWorld = ComputeWorldMatrix(*m_model->parent);
        DirectX::XMVECTOR determinant;
        const DirectX::XMMATRIX inverse = DirectX::XMMatrixInverse(&determinant, parentWorld);
        DirectX::XMFLOAT3 local{};
        DirectX::XMStoreFloat3(&local,
                               DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&world), inverse));
        m_model->transform.position[0] = local.x;
        m_model->transform.position[1] = local.y;
        m_model->transform.position[2] = local.z;
    }

    GameObject* m_model = nullptr;
    Lever m_lever = Lever::Lateral;
    bool m_bound = false;

    // Direccion del riel (unitaria, mundo) y distancia entre niveles.
    DirectX::XMFLOAT3 m_axis{1.0f, 0.0f, 0.0f};
    float m_step = tuning::kLeverFallbackStep;
    // El centro del mango en el nivel 1 (mundo): el punto del riel.
    DirectX::XMFLOAT3 m_railOrigin{};
    // La posicion del nodo del mango en el nivel 1 (mundo), que es de donde se
    // suma el desplazamiento. No es lo mismo que m_railOrigin: el origen del
    // nodo que sale del FBX no coincide con el centro de la malla.
    DirectX::XMFLOAT3 m_railRestWorld{};
    float m_restLocal[3]{0.0f, 0.0f, 0.0f};

    // Nivel "continuo" que se muestra (1..5) y al que se dirige.
    float m_shown = 1.0f;
    float m_goal = 1.0f;
    bool m_dragging = false;
    float m_grab = 0.0f;
    int m_lastDetent = 1;

    bool m_snapping = false;
    float m_snapFrom = 1.0f;
    float m_snapTo = 1.0f;
    float m_snapT = 0.0f;
};

STRACE_REGISTER_SCRIPT(LeverHandle)

#include "BlackHole.h"

#include "GameWorld.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Rendering/MaterialCache.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace strace;

namespace anomaly {

namespace {

constexpr const char* kNodePath = "BlackHole";
constexpr const char* kVolumeName = "Volume";
constexpr const wchar_t* kMaterial = L"Assets/Materials/BlackHole.strmat";

// EL VOLUMEN TIENE QUE ENVOLVER AL DISCO CON MARGEN, y no es un numero
// cualquiera: los rayos se DOBLAN, asi que uno que entra por el borde puede
// acabar cruzando el disco por detras. Con el volumen justo, esos rayos salen
// antes de llegar y el anillo de luz de detras del agujero -que es la mitad de
// lo que hace que se lea como un agujero negro- no aparece.
//
// Son los mismos factores del original (`_bound_radius`).
float BoundRadius(float sphereRadius, float discRadius) {
    return std::max(std::max(discRadius * 1.8f, sphereRadius * 8.0f), 0.001f);
}

// Los valores de reposo del original (sus @export). Son tambien lo que el
// `.strmat` tendria que decir, pero el material arranca en cero a proposito:
// un agujero negro que existe antes de que la fase 3 lo cree seria visible
// desde el primer frame de la partida.
struct State {
    GameObject* node = nullptr;
    GameObject* volume = nullptr;
    GameObject* owner = nullptr;

    // Lo que la cinematica y el conductor mueven. Son campos de este estado y
    // no del material porque un tween escribe en una direccion de memoria, y
    // la del `Material` cacheado se invalida con un `Clear()` del cache - que
    // es lo que el Editor hace al recargar del disco.
    float sphereRadius = 0.0f;
    float discRadius = 0.0f;
    float discOpacity = 0.0f;
    float discBrightness = 0.0f;
    float swirlSpeed = 0.0f;

    // Los que solo mueve el conductor.
    float discInnerRatio = 2.6f;
    float discFalloff = 1.0f;
    // Estos cinco eran constantes del shader hasta R6-d: el nacimiento y el
    // conductor no los mueven, pero los finales si (el apagado deshilacha el
    // disco subiendo el detalle del ruido y apagando la espiral).
    float thicknessRatio = 0.07f;
    float noiseDetail = 4.0f;
    float spiralTightness = 2.5f;
    float ringContrast = 0.25f;
    float filamentFlatten = 0.75f;
    float bend = 1.5f;
    float doppler = 0.55f;
    float turbulence = 0.7f;
    float filamentContrast = 3.0f;
    float filamentWidth = 0.7f;
    DirectX::XMFLOAT3 colorHot{1.0f, 0.95f, 0.80f};
    DirectX::XMFLOAT3 colorCold{1.0f, 0.30f, 0.05f};
    DirectX::XMFLOAT3 tilt{15.0f, 0.0f, 7.0f}; // grados, como el original

    // La fase del remolino NO SE ENVUELVE a 2*pi, y el original tambien lo
    // dice: el giro es diferencial -cada radio avanza a otra velocidad- asi que
    // un wrap daria un salto visible en la mitad del disco.
    float swirlPhase = 0.0f;

    float time = 0.0f;
    bool alive = false;
    bool visible = false;
    bool driving = false;
};

State& Get() {
    static State state;
    return state;
}

GameObject* ChildNamed(GameObject& node, const char* name) {
    for (const auto& child : node.children) {
        if (child && child->name == name) return child.get();
    }
    return nullptr;
}

// La normal del disco en el MUNDO, de su inclinacion en grados. El shader la
// recibe ya hecha porque calcularla ahi obligaria a pasarle los tres angulos y
// a rehacer la misma matriz por pixel.
DirectX::XMFLOAT3 DiscNormal(const DirectX::XMFLOAT3& tiltDegrees) {
    const DirectX::XMMATRIX rot = DirectX::XMMatrixRotationRollPitchYaw(
        DirectX::XMConvertToRadians(tiltDegrees.x), DirectX::XMConvertToRadians(tiltDegrees.y),
        DirectX::XMConvertToRadians(tiltDegrees.z));
    DirectX::XMFLOAT3 normal{};
    DirectX::XMStoreFloat3(&normal, DirectX::XMVector3Normalize(rot.r[1]));
    return normal;
}

float Lerp(float a, float b, float k) { return a + (b - a) * k; }

DirectX::XMFLOAT3 Lerp3(const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b, float k) {
    return {Lerp(a.x, b.x, k), Lerp(a.y, b.y, k), Lerp(a.z, b.z, k)};
}

void PushMaterial(const State& state) {
    MaterialCache* materials = SceneService::Materials();
    if (!materials) return;
    Material* m = materials->GetMutable(kMaterial);
    if (!m) return;

    const float bound = BoundRadius(state.sphereRadius, state.discRadius);
    // ~ISCO: deja un hueco negro visible entre el horizonte y el disco. El
    // minimo contra 0,8 del radio exterior es del original, y evita que con un
    // horizonte grande el borde interior se coma el disco entero.
    const float inner = std::min(state.sphereRadius * state.discInnerRatio, state.discRadius * 0.8f);
    const DirectX::XMFLOAT3 normal = DiscNormal(state.tilt);

    m->albedoColor = {state.colorCold.x, state.colorCold.y, state.colorCold.z,
                      // El alfa NO es la opacidad del disco: es lo que manda a
                      // este objeto a la cola de transparentes. La opacidad de
                      // verdad va en UserParams[5].y, y llega a 8 en el
                      // original - un alfa de 8 en el material seria opaco y lo
                      // sacaria de la cola.
                      0.5f};
    m->emissiveColor = state.colorHot;

    m->userParams[0] = {bound, state.sphereRadius, inner, state.discRadius};
    m->userParams[1] = {normal.x, normal.y, normal.z, state.bend};
    // El grosor es una FRACCION del radio del disco, no una medida absoluta:
    // asi la silueta no cambia al escalar el agujero. 0,07 es el del original.
    m->userParams[2] = {std::max(state.discRadius * state.thicknessRatio, 0.0001f), state.discBrightness,
                        state.doppler, state.discFalloff};
    // El detalle del ruido y las bandas van tambien relativos al tamano, por lo
    // mismo: `noise_detail / disc_radius` y `ring_count / disc_radius`.
    const float safeDisc = std::max(state.discRadius, 0.001f);
    m->userParams[3] = {state.turbulence, state.noiseDetail / safeDisc, state.spiralTightness, state.swirlPhase};
    m->userParams[4] = {state.ringContrast, 2.0f / safeDisc, state.filamentFlatten, state.filamentWidth};
    m->userParams[5] = {state.filamentContrast, state.discOpacity, 0.0f, 0.0f};
}

// El tamano del volumen, en la escala del nodo. La primitiva Sphere del motor
// tiene radio 0,5, asi que la escala es el DIAMETRO.
void ApplyVolume(State& state) {
    if (!state.volume) return;
    const float bound = BoundRadius(state.sphereRadius, state.discRadius);
    const float size = state.visible ? bound * 2.0f : 0.0001f;
    state.volume->transform.scale[0] = size;
    state.volume->transform.scale[1] = size;
    state.volume->transform.scale[2] = size;
}

void Apply() {
    State& state = Get();
    if (!state.node) return;
    ApplyVolume(state);
    PushMaterial(state);
}

void StartTween(float* target, float value, float seconds, Transition transition, Easing easing) {
    State& state = Get();
    if (seconds <= 0.0f) {
        *target = value;
        Apply();
        return;
    }
    TweenTo(target, value, seconds).Trans(transition).Ease(easing).Start(state.owner);
}

// EL CONDUCTOR: la simulacion mandando el aspecto. Port de `_process` de
// `black_hole_driver.gd`, con sus mismas constantes.
//
// El suavizado es exponencial y no lineal (`1 - exp(-follow * delta)`), que es
// lo que hace que responda igual a 30 que a 140 fps. Con un `lerp(a, b, 0.1)`
// por frame, el agujero negro seguiria al reactor al doble de velocidad en una
// maquina que vaya al doble.
void DriveFromSim(State& state, float delta) {
    const ReactorSim& sim = GameWorld::Sim();
    constexpr float kFollow = 1.2f;
    const float k = 1.0f - std::exp(-kFollow * delta);

    const float inst = sim.instability;
    const float mass = sim.coreMass;
    const float sat = std::clamp(sim.discSaturation / 100.0f, 0.0f, 1.0f);
    const float heat = std::clamp(sim.discTemp / 90000.0f, 0.0f, 1.0f);
    const float melt = sim.meltdown;
    const float ice = sim.frozen;
    const float spin = std::clamp(sim.coreSpin / 800000.0f, 0.0f, 1.0f);

    const float sphere =
        std::clamp(0.03f * (1.0f + 0.12f * std::log(1.0f + mass)), 0.022f, 0.07f) *
        (1.0f + melt * 0.4f);
    state.sphereRadius = Lerp(state.sphereRadius, sphere, k);

    const float disc =
        (0.36f + 0.14f * sat + 0.03f * std::sin(state.time * 7.0f) * inst) * (1.0f + melt);
    state.discRadius = Lerp(state.discRadius, disc, k);

    // En el derretimiento el disco se acerca al horizonte y se vuelve denso.
    state.discInnerRatio = Lerp(state.discInnerRatio, 2.6f - 0.8f * melt, k);
    state.discFalloff = Lerp(state.discFalloff, 1.0f - 0.3f * melt, k);
    state.discOpacity = Lerp(state.discOpacity, 0.3f + 0.2f * sat + 0.6f * melt, k);
    // Curvatura acotada: muy alta, casi todos los rayos caen al horizonte y el
    // disco desaparece.
    state.bend = Lerp(state.bend, 1.3f + 0.3f * std::clamp(mass / 50.0f, 0.0f, 1.0f), k);

    // Color por temperatura: rojo -> naranja -> blanco azulado.
    DirectX::XMFLOAT3 cold = Lerp3({0.9f, 0.18f, 0.04f}, {1.0f, 0.55f, 0.12f}, heat);
    const float toBlue = std::clamp((heat - 0.7f) / 0.3f, 0.0f, 1.0f);
    cold = Lerp3(cold, {0.55f, 0.7f, 1.0f}, toBlue * toBlue * (3.0f - 2.0f * toBlue));
    DirectX::XMFLOAT3 hot = Lerp3({1.0f, 0.82f, 0.55f}, {0.9f, 0.96f, 1.0f}, heat);
    // Derretimiento: blanco hirviendo con bordes rojo violeta. Congelamiento:
    // hielo.
    cold = Lerp3(cold, {1.0f, 0.1f, 0.35f}, melt);
    hot = Lerp3(hot, {1.0f, 1.0f, 0.95f}, melt);
    cold = Lerp3(cold, {0.55f, 0.85f, 1.0f}, ice);
    hot = Lerp3(hot, {0.95f, 1.0f, 1.0f}, ice);
    state.colorCold = Lerp3(state.colorCold, cold, k);
    state.colorHot = Lerp3(state.colorHot, hot, k);

    const float flicker =
        1.0f + inst * 0.35f * std::sin(state.time * 23.0f) * std::sin(state.time * 9.0f);
    state.discBrightness =
        Lerp(state.discBrightness,
             (1.4f + 1.6f * heat + inst * 1.5f + melt * 0.6f) * flicker * (1.0f - ice * 0.6f), k);

    state.doppler = Lerp(state.doppler, 0.2f + 0.6f * spin, k);
    state.swirlSpeed = Lerp(state.swirlSpeed, (0.7f + sim.discSpin / 20000.0f) * (1.0f - ice), k);
    state.turbulence = Lerp(state.turbulence, 0.6f + 0.4f * inst, k);

    // Contraste y ancho van JUNTOS: subir el contraste con brazos finos deja la
    // densidad en cero y el disco se deshace en jirones.
    const float fil = std::max(inst, melt);
    state.filamentContrast = Lerp(state.filamentContrast, 0.5f + 1.5f * fil, k);
    state.filamentWidth = Lerp(state.filamentWidth, 0.1f + 0.6f * fil, k);

    // El bamboleo. Al derretirse el disco se inclina hacia la sala: se ve de
    // frente, no de canto.
    const float wobble = (sim.coreMisalign / 40.0f + inst * 6.0f + melt * 10.0f) * (1.0f - ice);
    state.tilt = {15.0f + 20.0f * melt + std::sin(state.time * 1.3f) * wobble, 0.0f,
                  7.0f + 6.0f * melt + std::cos(state.time * 0.9f) * wobble};
}

} // namespace

void BlackHole::Install(GameObject* owner) {
    State& state = Get();
    state.owner = owner;

    state.node = FindByPath(SceneService::MutableRoots(), kNodePath);
    state.volume = state.node ? ChildNamed(*state.node, kVolumeName) : nullptr;
    if (!state.node || !state.volume) {
        Log::Error(L"[r3] no hay agujero negro en la escena (BlackHole/Volume)");
        return;
    }

    state.sphereRadius = 0.0f;
    state.discRadius = 0.0f;
    state.discOpacity = 0.0f;
    state.discBrightness = 0.0f;
    state.swirlSpeed = 0.0f;
    state.swirlPhase = 0.0f;
    state.discInnerRatio = 2.6f;
    state.discFalloff = 1.0f;
    state.thicknessRatio = 0.07f;
    state.noiseDetail = 4.0f;
    state.spiralTightness = 2.5f;
    state.ringContrast = 0.25f;
    state.filamentFlatten = 0.75f;
    state.bend = 1.5f;
    state.doppler = 0.55f;
    state.turbulence = 0.7f;
    state.filamentContrast = 3.0f;
    state.filamentWidth = 0.7f;
    state.colorHot = {1.0f, 0.95f, 0.80f};
    state.colorCold = {1.0f, 0.30f, 0.05f};
    state.tilt = {15.0f, 0.0f, 7.0f};
    state.time = 0.0f;
    state.alive = false;

    state.driving = SceneService::Materials() != nullptr;
    if (!state.driving) {
        Log::Warn(L"[r3] sin MaterialCache: el agujero negro no se puede animar");
    }

    Hide();
    Log::Info(L"[r3] agujero negro listo, escondido");
}

bool BlackHole::Ready() {
    const State& state = Get();
    return state.node && state.volume;
}

void BlackHole::Update(float deltaSeconds) {
    State& state = Get();
    if (!state.node) return;
    state.time += deltaSeconds;
    state.swirlPhase += state.swirlSpeed * deltaSeconds;
    if (state.alive) DriveFromSim(state, deltaSeconds);
    Apply();
}

void BlackHole::Prepare(const DirectX::XMFLOAT3& at) {
    State& state = Get();
    if (!state.node) return;

    // El nodo es una RAIZ de la escena, asi que su transform local ya es el del
    // mundo. Si algun dia cuelga de algo, esto tiene que pasar por la matriz
    // del padre - como hace LeverHandle.
    state.node->transform.position[0] = at.x;
    state.node->transform.position[1] = at.y;
    state.node->transform.position[2] = at.z;
    state.node->active = true;
    state.visible = true;

    // Diminuto y apagado, los mismos numeros del original.
    state.sphereRadius = 0.0005f;
    state.discRadius = 0.02f;
    state.discOpacity = 0.0f;
    state.discBrightness = 0.0f;
    Apply();
    Log::Info(L"[r3] agujero negro preparado en el centro del escudo");
}

void BlackHole::Hide() {
    State& state = Get();
    state.visible = false;
    state.alive = false;
    if (state.node) state.node->active = false;
    ApplyVolume(state);
}

bool BlackHole::Visible() { return Get().visible; }

void BlackHole::SphereRadiusTo(float radius, float seconds, Transition transition, Easing easing) {
    StartTween(&Get().sphereRadius, radius, seconds, transition, easing);
}

void BlackHole::DiscRadiusTo(float radius, float seconds, Transition transition, Easing easing) {
    StartTween(&Get().discRadius, radius, seconds, transition, easing);
}

void BlackHole::DiscOpacityTo(float opacity, float seconds) {
    StartTween(&Get().discOpacity, opacity, seconds, Transition::Linear, Easing::InOut);
}

void BlackHole::DiscBrightnessTo(float brightness, float seconds, Transition transition,
                                 Easing easing) {
    StartTween(&Get().discBrightness, brightness, seconds, transition, easing);
}

void BlackHole::SwirlSpeedTo(float speed, float seconds) {
    StartTween(&Get().swirlSpeed, speed, seconds, Transition::Quad, Easing::In);
}

void BlackHole::SetAlive(bool alive) {
    State& state = Get();
    state.alive = alive;
    Log::Info(alive ? L"[r3] el agujero negro pasa a seguir a la simulacion"
                    : L"[r3] el agujero negro deja de seguir a la simulacion");
}

bool BlackHole::Alive() { return Get().alive; }

namespace {

float* Field(BlackHole::Param param) {
    State& s = Get();
    switch (param) {
        case BlackHole::Param::SphereRadius: return &s.sphereRadius;
        case BlackHole::Param::DiscRadius: return &s.discRadius;
        case BlackHole::Param::DiscOpacity: return &s.discOpacity;
        case BlackHole::Param::DiscBrightness: return &s.discBrightness;
        case BlackHole::Param::SwirlSpeed: return &s.swirlSpeed;
        case BlackHole::Param::DiscInnerRatio: return &s.discInnerRatio;
        case BlackHole::Param::DiscFalloff: return &s.discFalloff;
        case BlackHole::Param::DiscThicknessRatio: return &s.thicknessRatio;
        case BlackHole::Param::Bend: return &s.bend;
        case BlackHole::Param::Doppler: return &s.doppler;
        case BlackHole::Param::Turbulence: return &s.turbulence;
        case BlackHole::Param::NoiseDetail: return &s.noiseDetail;
        case BlackHole::Param::SpiralTightness: return &s.spiralTightness;
        case BlackHole::Param::RingContrast: return &s.ringContrast;
        case BlackHole::Param::FilamentFlatten: return &s.filamentFlatten;
        case BlackHole::Param::FilamentWidth: return &s.filamentWidth;
        case BlackHole::Param::FilamentContrast: return &s.filamentContrast;
        case BlackHole::Param::TiltX: return &s.tilt.x;
        case BlackHole::Param::TiltY: return &s.tilt.y;
        case BlackHole::Param::TiltZ: return &s.tilt.z;
    }
    return nullptr;
}

// Los tweens de la crisis llevan un DUENO PROPIO y no el de la direccion: asi
// `KillTweens` los corta todos de una vez (el planificador cancela por dueno)
// sin llevarse por delante los de nadie mas. Es un objeto que nadie dibuja ni
// guarda: solo da una direccion con la que agruparlos.
GameObject& TweenOwner() {
    static GameObject owner;
    return owner;
}

void CrisisTween(float* target, float value, float seconds, Transition transition, Easing easing) {
    if (!target) return;
    if (seconds <= 0.0f) {
        *target = value;
        Apply();
        return;
    }
    TweenTo(target, value, seconds).Trans(transition).Ease(easing).Start(&TweenOwner());
}

} // namespace

void BlackHole::To(Param param, float value, float seconds, Transition transition, Easing easing) {
    CrisisTween(Field(param), value, seconds, transition, easing);
}

float BlackHole::Value(Param param) {
    const float* f = Field(param);
    return f ? *f : 0.0f;
}

void BlackHole::ColdTo(const DirectX::XMFLOAT3& cold, float seconds) {
    State& s = anomaly::Get();
    CrisisTween(&s.colorCold.x, cold.x, seconds, Transition::Linear, Easing::InOut);
    CrisisTween(&s.colorCold.y, cold.y, seconds, Transition::Linear, Easing::InOut);
    CrisisTween(&s.colorCold.z, cold.z, seconds, Transition::Linear, Easing::InOut);
}

void BlackHole::HotTo(const DirectX::XMFLOAT3& hot, float seconds) {
    State& s = anomaly::Get();
    CrisisTween(&s.colorHot.x, hot.x, seconds, Transition::Linear, Easing::InOut);
    CrisisTween(&s.colorHot.y, hot.y, seconds, Transition::Linear, Easing::InOut);
    CrisisTween(&s.colorHot.z, hot.z, seconds, Transition::Linear, Easing::InOut);
}

DirectX::XMFLOAT3 BlackHole::Cold() { return anomaly::Get().colorCold; }
DirectX::XMFLOAT3 BlackHole::Hot() { return anomaly::Get().colorHot; }

void BlackHole::KillTweens() { CoroutineScheduler::CancelOwner(&TweenOwner()); }

DirectX::XMFLOAT3 BlackHole::Center() {
    const State& s = anomaly::Get();
    if (!s.node) return {0.0f, 0.0f, 0.0f};
    return {s.node->transform.position[0], s.node->transform.position[1], s.node->transform.position[2]};
}

DirectX::XMFLOAT3 BlackHole::DiscNormal() { return anomaly::DiscNormal(anomaly::Get().tilt); }

float BlackHole::SphereRadius() { return Get().sphereRadius; }
float BlackHole::DiscRadius() { return Get().discRadius; }
float BlackHole::DiscOpacity() { return Get().discOpacity; }
float BlackHole::DiscBrightness() { return Get().discBrightness; }
float BlackHole::SwirlSpeed() { return Get().swirlSpeed; }
float BlackHole::SwirlPhase() { return Get().swirlPhase; }
bool BlackHole::DrivingMaterial() { return Get().driving; }

} // namespace anomaly

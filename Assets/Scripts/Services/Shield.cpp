#include "Shield.h"

#include "Sparks.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Tween.h"
#include "Engine/Rendering/MaterialCache.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

using namespace strace;

namespace anomaly {

namespace {

// El nodo que el convertidor trajo de Godot, y las tres piezas que se le
// agregaron a mano en la escena (ver docs/02: son datos, no codigo, asi que se
// pueden mover en el Editor sin recompilar nada).
constexpr const char* kShieldPath = "Outside/GravityShield";

// El material del casco. Se nombra aqui y no se saca del nodo a proposito: si
// alguien le cambia el material al `Shell` desde el Editor, lo que hay que ver
// es que el escudo deja de responder - no que este servicio empiece a escribir
// en un material que no es suyo.
constexpr const wchar_t* kShellMaterial = L"Assets/Materials/Shield.strmat";
// El de la semilla, por la misma razon. Es `plasma_ball` como en el original, y
// de el solo se escribe la energia: los colores son los del `.strmat`, que el
// original tambien fijaba una vez al construir el escudo y no volvia a tocar.
constexpr const wchar_t* kSeedMaterial = L"Assets/Materials/ShieldSeed.strmat";

// CUATRO HUECOS DE ONDA, como el original. No es una limitacion que haya que
// quitar: son cuatro `float4` del material, y con mas de cuatro frentes a la
// vez la esfera se lee como ruido en vez de como golpes.
constexpr int kRippleSlots = 4;

// Lo que tarda una onda en apagarse. El mismo 1,4 s del original, y el mismo
// que usa el shader para desvanecerla - si los dos numeros se separan, la onda
// se retira con el anillo todavia encendido.
constexpr float kRippleLife = 1.4f;
constexpr const char* kShellName = "Shell";
constexpr const char* kSeedName = "Seed";
constexpr const char* kGlowName = "Glow";

// Los numeros del original (sus @export y sus constantes).
constexpr float kRadius = 0.5f;          // metros
constexpr float kCompressShrink = 0.25f; // cuanto se achica comprimido del todo
constexpr float kFlashDecay = 2.2f;      // por segundo
constexpr float kSeedBeatHz = 12.0f;     // rad/s del latido de la semilla
constexpr float kSeedBeatDepth = 0.06f;

// COMO SE CONVIERTE "CUANTO BRILLA EL CAMPO" EN UNA LUZ.
//
// No hay un numero del original que copiar: alla esto son tres shaders y la
// escena no se ilumina con ellos. Asi que los pesos salen de que cada cosa
// APORTA a lo que se ve, y en que orden de importancia:
//
//   la semilla es el nucleo caliente y lo que mas brilla (0,45 por unidad de
//   energia, que llega a 2,2 -> casi 1,0),
//   el campo cargado es un resplandor de fondo (0,35 a densidad 1),
//   y un destello se suma encima sin sustituir a nada (0,5 por unidad).
//
// Sumados dan algo del orden de 2 en el climax, que es el doble de las luces de
// los emisores (1,0) - correcto: en ese momento el escudo ES la fuente de luz
// de la escena.
//
// Los tres van x2 desde el 9/10/2026, cuando se doblaron todas las luces de la
// escena: si solo se doblaba la sala, el escudo dejaba de ser la fuente de luz
// del climax. Las proporciones de arriba siguen valiendo, al doble.
constexpr float kGlowFromEnergy = 0.9f;
constexpr float kGlowFromDensity = 0.7f;
constexpr float kGlowFromFlash = 1.0f;

struct State {
    GameObject* node = nullptr;
    GameObject* shell = nullptr;
    GameObject* seed = nullptr;
    GameObject* glow = nullptr;
    GameObject* owner = nullptr;

    // Los valores que los tweens escriben. Son campos de este estado y no del
    // GameObject a proposito: un tween escribe en una direccion de memoria, y
    // la de una variable de aqui vive tanto como el proceso - mientras que un
    // `transform.scale[0]` pertenece a un nodo que un cambio de escena destruye.
    // El puente entre las dos cosas es Apply(), una vez por frame.
    float density = 0.0f;
    float build = 0.0f;
    float compression = 0.0f;
    float seedSize = 0.0f;
    float seedEnergy = 0.0f;
    float flash = 0.0f;
    int ripples = 0;
    // El color del campo, el del borde y el brillo total: los mueve la crisis.
    DirectX::XMFLOAT3 color{0.35f, 0.8f, 1.0f};
    DirectX::XMFLOAT3 rim{0.7f, 0.95f, 1.0f};
    float brightness = 1.5f;
    bool calm = false;

    float time = 0.0f;
    bool visible = false;
    bool warned = false;

    // Las cuatro ondas vivas: xyz de donde vino el golpe, w su edad. Negativa
    // = hueco libre. Es el `_ripples` del original, con su indice en circulo.
    DirectX::XMFLOAT4 rippleSlots[kRippleSlots] = {};
    int nextRipple = 0;
    bool drivingMaterial = false;
};

State& Get() {
    static State state;
    return state;
}

// Definida mas abajo, con su explicacion. Se declara aqui porque `Apply` la
// llama y `Apply` va antes: el orden de este archivo es "primero lo que se ve
// en la escena, despues lo que se le manda al material", y cambiarlo para
// contentar al compilador seria peor de leer.
void PushMaterial(const struct State& state);

GameObject* ChildNamed(GameObject& node, const char* name) {
    for (const auto& child : node.children) {
        if (child && child->name == name) return child.get();
    }
    return nullptr;
}

// Lo que los tweens acabaron de escribir, puesto en la escena. Todo junto y una
// vez por frame, y no cada setter escribiendo su pieza, porque la escala del
// casco depende de DOS cosas (el radio y la compresion) y la de la semilla de
// otras dos (su tamano y el latido): repartido, el ultimo que escribiera
// pisaria al otro.
void Apply() {
    State& state = Get();
    if (!state.node) return;

    if (state.shell) {
        // REMASTER: el casco nace un poco chico y se infla mientras se teje, respira
        // apenas, y cada golpe lo hincha un pelo. Quieto del todo parecia una
        // calcomania sobre el fondo.
        const float born = 0.86f + 0.14f * std::min(std::max(state.build, 0.0f), 1.0f);
        const float alive = 1.0f + 0.006f * std::sin(state.time * 1.7f) + 0.022f * std::min(state.flash, 1.5f);
        const float shell = kRadius * 2.0f * born * alive * (1.0f - state.compression * kCompressShrink);
        state.shell->transform.scale[0] = shell;
        state.shell->transform.scale[1] = shell;
        state.shell->transform.scale[2] = shell;
    }

    if (state.seed) {
        // El latido del original: un 6% arriba y abajo a 12 rad/s. Se deriva
        // del reloj y no se integra porque no es un giro - un salto de fase en
        // un pulso no se ve, y en un giro si.
        const float beat = 1.0f + kSeedBeatDepth * std::sin(state.time * kSeedBeatHz);
        const float size = std::max(state.seedSize, 0.0001f) * beat;
        state.seed->transform.scale[0] = size;
        state.seed->transform.scale[1] = size;
        state.seed->transform.scale[2] = size;
        // Por debajo de un milimetro la semilla no existe todavia. El original
        // hace lo mismo (`visible = seed_size > 0.001`), y hace falta: una
        // esfera de escala 0,0001 sigue siendo un pixel encendido en el centro.
        state.seed->active = state.visible && state.seedSize > 0.001f;
    }

    if (state.glow && state.glow->light) {
        const float lit = state.visible ? 1.0f : 0.0f;
        state.glow->light->intensity =
            lit * (kGlowFromEnergy * state.seedEnergy + kGlowFromDensity * state.density +
                   kGlowFromFlash * state.flash);
    }

    PushMaterial(state);
}

// -1..1 en las tres componentes, normalizado. Es el `_random_dir()` del
// original: la direccion de un golpe que no viene de ningun sitio concreto.
DirectX::XMFLOAT3 RandomDirection() {
    const auto axis = [] {
        return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX) * 2.0f - 1.0f;
    };
    DirectX::XMFLOAT3 dir{axis(), axis(), axis()};
    const float length = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    // Justo en el centro del cubo no hay direccion que devolver. Pasa una vez
    // entre millones y da un NaN que se propaga al shader, asi que se contesta
    // "arriba" en vez de dividir por cero.
    if (length < 1e-4f) return {0.0f, 1.0f, 0.0f};
    return {dir.x / length, dir.y / length, dir.z / length};
}

// Los parametros al material del casco. UNA vez por frame, desde Apply.
//
// Se escribe en el `Material` cacheado POR RUTA, que es el mismo que el
// renderer va a leer este frame - de ahi que esto se vea sin nada mas. Si el
// cache no esta (no hay escena instalada, o el material todavia no se resolvio
// ni una vez), no se hace nada y `DrivingMaterial()` lo dice: el shader se
// queda animandose solo con `Time.x`, que se PARECE a funcionar.
void PushMaterial(const State& state) {
    MaterialCache* materials = SceneService::Materials();
    if (!materials) return;
    Material* shell = materials->GetMutable(kShellMaterial);
    if (!shell) return;

    shell->userParams[0] = {state.build, state.density, state.flash, state.compression};
    // El color es del ESTADO y no del `.strmat` desde R6-d: el material dice
    // el de reposo y la partida lo tine. El alfa escala con el brillo - 0,22
    // es el del material con el brillo de reposo (1,5).
    shell->albedoColor = {state.color.x, state.color.y, state.color.z, 0.22f * state.brightness / 1.5f};
    shell->emissiveColor = state.rim;
    for (int i = 0; i < kRippleSlots; ++i) {
        shell->userParams[1 + i] = state.rippleSlots[i];
    }

    // La energia de la semilla, el `_ball_mat.set_shader_parameter("energy",
    // seed_energy)` del original. Sin esto el shader se queda con el 1 del
    // `.strmat`: encendida en reposo, y el colapso de la fase 3 (la energia a
    // cero en cinco segundos) no se veria apagarse.
    if (Material* seed = materials->GetMutable(kSeedMaterial)) {
        seed->userParams[0].x = state.seedEnergy;
    }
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

} // namespace

void Shield::Install(GameObject* owner) {
    State& state = Get();
    state.owner = owner;

    state.node = FindByPath(SceneService::MutableRoots(), kShieldPath);
    state.shell = state.node ? ChildNamed(*state.node, kShellName) : nullptr;
    state.seed = state.node ? ChildNamed(*state.node, kSeedName) : nullptr;
    state.glow = state.node ? ChildNamed(*state.node, kGlowName) : nullptr;

    if (!state.node) {
        if (!state.warned) {
            state.warned = true;
            Log::Error(L"[r5] no hay nodo de escudo en Outside/GravityShield");
        }
        return;
    }
    if (!state.shell || !state.seed || !state.glow || !state.glow->light) {
        if (!state.warned) {
            state.warned = true;
            Log::Error(L"[r5] el escudo esta incompleto: faltan Shell/Seed/Glow (o Glow no es luz)");
        }
    }

    // Todo a cero y escondido. Hace falta de verdad: el estado de un
    // `Scripts.dll` sobrevive a Detener y volver a Play, asi que sin esto la
    // segunda partida empieza con el escudo formado.
    state.density = 0.0f;
    state.build = 0.0f;
    state.compression = 0.0f;
    state.seedSize = 0.0f;
    state.seedEnergy = 0.0f;
    state.flash = 0.0f;
    state.ripples = 0;
    state.color = {0.35f, 0.8f, 1.0f};
    state.rim = {0.7f, 0.95f, 1.0f};
    state.brightness = 1.5f;
    state.time = 0.0f;
    state.visible = false;
    for (DirectX::XMFLOAT4& ripple : state.rippleSlots) ripple = {0.0f, 1.0f, 0.0f, -1.0f};
    state.nextRipple = 0;
    state.drivingMaterial = SceneService::Materials() != nullptr;
    if (!state.drivingMaterial) {
        Log::Warn(L"[r5] sin MaterialCache: el escudo no puede animar su shader");
    }

    // Los tweens de la partida anterior no hacen falta cancelarlos aqui, y vale
    // anotar por que: `ScriptInstanceManager::Stop` llama a `CancelAll()` antes
    // de los OnDestroy, asi que al Detener no queda ninguno vivo. Si eso
    // cambiara, este es el sitio - los tweens de este servicio escriben en el
    // estado de arriba, que sobrevive a la partida.
    Hide();
    Apply();
    Log::Info(L"[r5] escudo listo en Outside/GravityShield");
}

bool Shield::Ready() {
    const State& state = Get();
    return state.node && state.shell && state.seed && state.glow && state.glow->light;
}

void Shield::Update(float deltaSeconds) {
    State& state = Get();
    if (!state.node) return;
    state.time += deltaSeconds;
    if (state.flash > 0.0f) {
        state.flash = std::max(state.flash - deltaSeconds * kFlashDecay, 0.0f);
    }

    // Las ondas envejecen y se retiran. El original hace exactamente esto: `w`
    // sube con el delta y a partir de 1,4 s el hueco vuelve a quedar libre.
    for (DirectX::XMFLOAT4& ripple : state.rippleSlots) {
        if (ripple.w < 0.0f) continue;
        ripple.w += deltaSeconds;
        if (ripple.w > kRippleLife) ripple.w = -1.0f;
    }

    Apply();
}

void Shield::Show() {
    State& state = Get();
    state.visible = true;
    if (state.node) state.node->active = true;
    Apply();
}

void Shield::Hide() {
    State& state = Get();
    state.visible = false;
    // Se apaga el NODO, no cada pieza: `active` se hereda, asi que esto apaga
    // el casco, la semilla y la luz de una vez - y el dia que el escudo tenga
    // una pieza mas, se apaga sola.
    if (state.node) state.node->active = false;
    Apply();
}

DirectX::XMFLOAT3 Shield::Center() {
    const State& state = Get();
    // Con la escala de `Outside`: ComputeWorldPosition se la salta y los
    // laseres apuntaban dos metros por delante del escudo.
    return state.node ? ComputeWorldPoint(*state.node) : DirectX::XMFLOAT3{0.0f, 0.0f, 0.0f};
}

bool Shield::Visible() { return Get().visible; }

void Shield::SeedTo(float size, float energy, float seconds) {
    State& state = Get();
    // Back/Out en el tamano y lineal en la energia: son las dos curvas del
    // original, y la diferencia importa - la semilla se pasa un poco al crecer
    // (eso es el Back) mientras el brillo la sigue de frente.
    StartTween(&state.seedSize, size, seconds, Transition::Back, Easing::Out);
    StartTween(&state.seedEnergy, energy, seconds, Transition::Linear, Easing::InOut);
}

void Shield::SeedSizeTo(float size, float seconds, Transition transition, Easing easing) {
    StartTween(&Get().seedSize, size, seconds, transition, easing);
}

void Shield::SeedEnergyTo(float energy, float seconds, Transition transition, Easing easing) {
    StartTween(&Get().seedEnergy, energy, seconds, transition, easing);
}

void Shield::DensityTo(float value, float seconds) {
    StartTween(&Get().density, value, seconds, Transition::Sine, Easing::InOut);
}

void Shield::CompressTo(float value, float seconds) {
    StartTween(&Get().compression, value, seconds, Transition::Sine, Easing::InOut);
}

void Shield::Flash(float amount) {
    State& state = Get();
    // Por el maximo, como en el original: dos golpes en el mismo frame dan un
    // destello, no la suma de los dos.
    if (state.calm) amount *= 0.35f;
    state.flash = std::max(state.flash, amount);
    Apply();
}

void Shield::TintTo(const DirectX::XMFLOAT3& color, const DirectX::XMFLOAT3& rim, float seconds) {
    State& state = Get();
    StartTween(&state.color.x, color.x, seconds, Transition::Linear, Easing::InOut);
    StartTween(&state.color.y, color.y, seconds, Transition::Linear, Easing::InOut);
    StartTween(&state.color.z, color.z, seconds, Transition::Linear, Easing::InOut);
    StartTween(&state.rim.x, rim.x, seconds, Transition::Linear, Easing::InOut);
    StartTween(&state.rim.y, rim.y, seconds, Transition::Linear, Easing::InOut);
    StartTween(&state.rim.z, rim.z, seconds, Transition::Linear, Easing::InOut);
}

void Shield::BrightnessTo(float value, float seconds) {
    StartTween(&Get().brightness, value, seconds, Transition::Linear, Easing::InOut);
}

void Shield::Shatter() {
    State& state = Get();
    Flash(2.5f);
    // Los fragmentos salen de la SUPERFICIE del casco (ya achicado si lo
    // estaba), del color del borde al del campo.
    const float radius = kRadius * (1.0f - state.compression * kCompressShrink);
    Sparks::ShieldShards(Center(), radius, state.rim, state.color);
    StartTween(&state.density, 0.0f, 0.25f, Transition::Linear, Easing::InOut);
    StartTween(&state.build, 0.0f, 0.4f, Transition::Linear, Easing::InOut);
    StartTween(&state.brightness, 0.0f, 0.5f, Transition::Linear, Easing::InOut);
}

DirectX::XMFLOAT3 Shield::Color() { return Get().color; }
float Shield::Brightness() { return Get().brightness; }
void Shield::SetCalm(bool calm) { Get().calm = calm; }

void Shield::BuildTo(float value, float seconds) {
    StartTween(&Get().build, value, seconds, Transition::Sine, Easing::Out);
}

void Shield::Ripple() { Ripple(RandomDirection()); }

void Shield::Ripple(const DirectX::XMFLOAT3& direction) {
    State& state = Get();
    ++state.ripples;
    // En circulo: la quinta onda pisa a la primera. Es lo que hace el original,
    // y es lo correcto - la que pisa es siempre la mas vieja.
    state.rippleSlots[state.nextRipple] = {direction.x, direction.y, direction.z, 0.0f};
    state.nextRipple = (state.nextRipple + 1) % kRippleSlots;
    Apply();
}

float Shield::Density() { return Get().density; }
float Shield::Build() { return Get().build; }
float Shield::Compression() { return Get().compression; }
float Shield::SeedSize() { return Get().seedSize; }
float Shield::SeedEnergy() { return Get().seedEnergy; }
float Shield::FlashAmount() { return Get().flash; }
int Shield::Ripples() { return Get().ripples; }

int Shield::RipplesAlive() {
    int alive = 0;
    for (const DirectX::XMFLOAT4& ripple : Get().rippleSlots) alive += ripple.w >= 0.0f;
    return alive;
}

bool Shield::DrivingMaterial() { return Get().drivingMaterial; }

float Shield::GlowIntensity() {
    const State& state = Get();
    if (!state.glow || !state.glow->light) return 0.0f;
    return state.glow->light->intensity;
}

} // namespace anomaly

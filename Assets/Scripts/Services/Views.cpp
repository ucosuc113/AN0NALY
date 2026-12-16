#include "Views.h"

#include "Pointer.h"
#include "SplitView.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Gameplay/Tween.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Text.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <unordered_map>

using namespace strace;

namespace anomaly {

namespace {

// Una vista registrada desde el codigo: donde va la camara y como queda
// orientada, ya en angulos del motor.
struct Placement {
    DirectX::XMFLOAT3 position{0.0f, 0.0f, 0.0f};
    DirectX::XMFLOAT3 rotation{0.0f, 0.0f, 0.0f};
};

struct ViewsState {
    GameObject* camera = nullptr;
    GameObject* root = nullptr;
    std::string current;
    std::string home = "Room";
    bool cinematic = false;

    std::unordered_map<std::string, Placement> registered;
    std::unordered_map<std::string, std::string> parents;

    // La vista actual, sin empuje ni sacudida. Es lo que hace que las dos sean
    // un desplazamiento y no una posicion: sin guardar el punto de partida,
    // cada frame empujaria desde donde lo dejo el anterior y la camara se iria
    // a la deriva.
    Placement base;
    bool hasBase = false;

    // El empuje: hacia donde va (en el espacio local de la vista), cuanto
    // tarda, y cuanto lleva recorrido.
    DirectX::XMFLOAT3 dollyTarget{0.0f, 0.0f, 0.0f};
    float dollyTime = 0.0f;
    float dollyT = 0.0f;

    float shakeAmount = 0.0f;
    float shakeTime = 0.0f;
    float shakeT = 0.0f;
    DirectX::XMFLOAT3 shakeOffset{0.0f, 0.0f, 0.0f};
    float shakeStep = 0.0f;
};

ViewsState& State() {
    static ViewsState state;
    return state;
}

GameObject* MarkerNamed(GameObject* root, const std::string& name) {
    if (!root) return nullptr;
    for (const auto& child : root->children) {
        if (child && child->name == name) return child.get();
    }
    return nullptr;
}

// Los ejes de la camara en el mundo, para el empuje y la sacudida. Salen de la
// matriz de la escena y no de la rotacion a mano por lo de siempre: la camara
// cuelga del nodo CameraViews y componer angulos de Euler a mano es como se
// llega a un empuje que se va de lado.
void CameraAxes(const GameObject& camera, DirectX::XMFLOAT3& right, DirectX::XMFLOAT3& up,
                DirectX::XMFLOAT3& forward) {
    const DirectX::XMMATRIX world = ComputeWorldRotationTranslation(camera);
    DirectX::XMStoreFloat3(&right, DirectX::XMVector3Normalize(world.r[0]));
    DirectX::XMStoreFloat3(&up, DirectX::XMVector3Normalize(world.r[1]));
    DirectX::XMStoreFloat3(&forward, DirectX::XMVector3Normalize(world.r[2]));
}

// LOS ANGULOS DE UNA MIRADA, EN LA CONVENCION DE ESTE MOTOR.
//
// `ComputeGameCameraView` construye la vista de una camara asi: rotacion
// (0,0,0) mira hacia +Z con +Y arriba, y la rotacion se compone
// Z * X * Y (el orden de `XMMatrixRotationRollPitchYaw`). De ahi que el frente
// sea
//
//     forward = (cos p * sin y,  -sin p,  cos p * cos y)
//
// con p = rotacion en X e y = rotacion en Y. Invertirlo es despejar esas dos:
// el cabeceo del componente vertical y el giro del atan2 de los otros dos. El
// roll se queda en cero, que es lo correcto para un plano de camara (una
// cinematica que rola la camara lo pide explicitamente, no por descuido).
//
// Vale la pena decir que esto NO es lo mismo que `Basis.looking_at` de Godot,
// aunque se use para lo mismo: alla el motor es diestro y el frente de una
// camara es -Z. Traducir el original sin rehacer la cuenta es como se llega a
// una camara que mira exactamente al lado opuesto - y eso ya mordio una vez, en
// el mapa UV de las pantallas.
DirectX::XMFLOAT3 EulerLookingAt(const DirectX::XMFLOAT3& from, const DirectX::XMFLOAT3& to) {
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float dz = to.z - from.z;
    const float length = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (length < 1e-6f) return {0.0f, 0.0f, 0.0f};

    const float fx = dx / length, fy = dy / length, fz = dz / length;
    constexpr float kToDegrees = 57.2957795f;
    const float pitch = std::asin(std::clamp(-fy, -1.0f, 1.0f)) * kToDegrees;
    const float yaw = std::atan2(fx, fz) * kToDegrees;
    return {pitch, yaw, 0.0f};
}

// -1..1, sin depender de que nadie siembre nada. La sacudida no tiene que ser
// reproducible y si tiene que ser distinta en cada golpe.
float Signed01() {
    return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX) * 2.0f - 1.0f;
}

// La vista actual mas el empuje y la sacudida, escrito en la camara. Todo junto
// y en un solo sitio: con dos escritores, el ultimo pisa al otro y la sacudida
// cancela el empuje.
void Apply() {
    ViewsState& state = State();
    if (!state.camera || !state.hasBase) return;

    DirectX::XMFLOAT3 right{1.0f, 0.0f, 0.0f}, up{0.0f, 1.0f, 0.0f}, forward{0.0f, 0.0f, 1.0f};
    for (int i = 0; i < 3; ++i) state.camera->transform.rotation[i] = (&state.base.rotation.x)[i];
    // Los ejes se toman con la ROTACION ya puesta y la posicion todavia en la
    // base: el empuje es local a la vista, asi que sus ejes son los de la vista.
    CameraAxes(*state.camera, right, up, forward);

    const float k = state.dollyTime > 0.0f ? EaseValue(Transition::Sine, Easing::InOut,
                                                       state.dollyT / state.dollyTime)
                                           : 0.0f;
    const DirectX::XMFLOAT3& d = state.dollyTarget;
    const DirectX::XMFLOAT3& s = state.shakeOffset;

    state.camera->transform.position[0] =
        state.base.position.x + (right.x * d.x + up.x * d.y + forward.x * d.z) * k + s.x;
    state.camera->transform.position[1] =
        state.base.position.y + (right.y * d.x + up.y * d.y + forward.y * d.z) * k + s.y;
    state.camera->transform.position[2] =
        state.base.position.z + (right.z * d.x + up.z * d.y + forward.z * d.z) * k + s.z;
}

} // namespace

void Views::SetContext(GameObject* camera, GameObject* viewsRoot) {
    ViewsState& state = State();
    state.camera = camera;
    state.root = viewsRoot;
    state.current.clear();
    // El estado sobrevive a recargar la escena, y un final termina en plena
    // cinematica: sin esto la partida siguiente nace sin poder enfocar nada.
    state.cinematic = false;
    GoTo(state.home);
}

void Views::ClearContext() {
    ViewsState& state = State();
    state.camera = nullptr;
    state.root = nullptr;
    state.current.clear();
    state.hasBase = false;
}

bool Views::Ready() { return State().camera != nullptr && State().root != nullptr; }

bool Views::GoTo(const std::string& view) {
    ViewsState& state = State();
    if (!state.camera || !state.root) return false;
    const GameObject* marker = MarkerNamed(state.root, view);
    const auto registered = state.registered.find(view);
    if (!marker && registered == state.registered.end()) {
        Log::Warn(L"[r1] no hay vista de camara '" + Utf8ToWide(view) + L"'");
        return false;
    }
    if (state.current == view) return true;

    // LA VISTA DEL PANEL ES UNA PANTALLA PARTIDA, Y AQUI TODAVIA NO PUEDE
    // SERLO.
    //
    // En el juego, "Panel" no mueve la camara al panel: deja la camara de la
    // sala arriba y abre una franja abajo con una SEGUNDA camara mirando la
    // cubierta desde arriba (split_view.gd). Esa segunda camara es el marcador
    // hijo `PaneCamera`, y por eso su rotacion es tan rara: mira hacia abajo y
    // esta rolada para que el lado largo del panel quede horizontal en una
    // franja ancha y baja.
    //
    // Dos camaras del mismo mundo en el mismo frame es render a textura, o sea
    // M4, o sea R2. Mientras tanto la vista del panel usa esa camara A PANTALLA
    // COMPLETA: se pierde la composicion, no se pierde nada de R1 - se ve el
    // panel entero y se le puede hacer clic, que es lo que esta rebanada
    // entrega. Cuando M4 este, esto vuelve a ser una franja y el picking ya
    // sabe convertir un pixel en un rayo de la camara que toque.
    if (marker) {
        // LA CAMARA VA AL MARCADOR, NO A SU HIJO. Y eso es lo que cambio con
        // M4-b: antes, la vista del panel plantaba la camara de la sala EN la
        // camara de la franja y mostraba el panel a pantalla completa, porque
        // dos camaras del mismo mundo en el mismo frame no se podian.
        //
        // Ahora si (Engine/Rendering/SceneViews.h): la camara de la sala se
        // queda donde dice el marcador y la franja la dibuja `SplitView` con
        // la camara hija. La composicion del original vuelve entera.
        state.base.position = ComputeWorldPosition(*marker);
        state.base.rotation = {marker->transform.rotation[0], marker->transform.rotation[1],
                               marker->transform.rotation[2]};
    } else {
        // Una vista registrada ya viene en el mundo y con sus angulos hechos
        // (ver Register). El marcador gana si existen los dos: asi alguien que
        // quiera fijar un plano de la cinematica lo hace poniendo un nodo en la
        // escena con ese nombre, sin tocar codigo.
        state.base = registered->second;
    }
    state.hasBase = true;

    // Un corte borra el empuje y la sacudida del plano anterior. Es lo que hace
    // que sean un desplazamiento SOBRE una vista y no un estado de la camara:
    // heredarlos dejaria el plano nuevo corrido desde el primer frame.
    //
    // Se BORRAN, no se cierran con StopDolly: eso hornea lo recorrido en la
    // base, y la base que hay aqui ya es la del plano nuevo - el empuje del
    // plano anterior le quedaria sumado.
    state.dollyTarget = {0.0f, 0.0f, 0.0f};
    state.dollyTime = 0.0f;
    state.dollyT = 0.0f;
    state.shakeAmount = 0.0f;
    state.shakeOffset = {0.0f, 0.0f, 0.0f};
    Apply();
    // El campo de vision NO se toca, y vale la pena decir por que no se copia
    // el de `split_view.gd` (20,5 grados): ese es un fov VERTICAL para una
    // franja cinco veces mas ancha que alta, asi que lo que abarca de lado es
    // enorme. Puesto sobre una pantalla 16:9 recortaria el panel a un tercio.
    // Da la casualidad de que el fov de la sala (54 grados) abarca casi
    // exactamente lo mismo de lado que la franja, asi que a pantalla completa
    // el encuadre correcto es el que la camara ya tiene.
    state.current = view;

    // La franja del panel se abre en la vista del panel y en ninguna otra.
    // Va aqui y no en quien llame a GoTo porque es parte de LO QUE ESA VISTA
    // ES, no de quien la pide.
    if (view == "Panel") {
        SplitView::Open();
    } else {
        SplitView::Close();
    }

    // Un cambio de vista suelta el puntero: si no, la palanca que se estaba
    // arrastrando sigue agarrada desde otra habitacion.
    Pointer::Clear();
    Log::Info(L"[r1] vista: " + Utf8ToWide(view));
    return true;
}

void Views::SetCinematic(bool on) { State().cinematic = on; }
bool Views::Cinematic() { return State().cinematic; }

void Views::Back() {
    // Durante una secuencia no hay vuelta atras: el boton BACK ni siquiera
    // aparece en el juego, y la tecla no tiene que hacer de puerta trasera.
    if (State().cinematic) return;
    GoTo(ParentOf(State().current));
}

std::string Views::ParentOf(const std::string& view) {
    ViewsState& state = State();
    const auto it = state.parents.find(view);
    if (it == state.parents.end() || it->second.empty() || it->second == view) return state.home;
    return it->second;
}

bool Views::Has(const std::string& view) {
    ViewsState& state = State();
    if (MarkerNamed(state.root, view)) return true;
    return state.registered.find(view) != state.registered.end();
}

void Views::Register(const std::string& view, const DirectX::XMFLOAT3& eye,
                     const DirectX::XMFLOAT3& target, const std::string& parent) {
    ViewsState& state = State();
    Placement placement;
    placement.position = eye;
    placement.rotation = EulerLookingAt(eye, target);
    state.registered[view] = placement;
    state.parents[view] = parent;
    Log::Info(L"[r5] vista registrada '" + Utf8ToWide(view) + L"'");
}

void Views::ClearRegistered() {
    State().registered.clear();
    State().parents.clear();
}

void Views::Dolly(const DirectX::XMFLOAT3& localOffset, float seconds) {
    ViewsState& state = State();
    if (seconds <= 0.0f) return;
    state.dollyTarget = localOffset;
    state.dollyTime = seconds;
    state.dollyT = 0.0f;
}

void Views::StopDolly() {
    ViewsState& state = State();
    // El empuje se corta DONDE ESTA, no se deshace: en el original, matar el
    // tween deja la camara donde llego. Como aqui la posicion se recalcula de la
    // base cada frame, "donde esta" hay que hornearlo en la base o la camara
    // saltaria de vuelta al marcador.
    if (state.dollyTime > 0.0f && state.camera) {
        const float k = EaseValue(Transition::Sine, Easing::InOut, state.dollyT / state.dollyTime);
        DirectX::XMFLOAT3 right{1.0f, 0.0f, 0.0f}, up{0.0f, 1.0f, 0.0f}, forward{0.0f, 0.0f, 1.0f};
        CameraAxes(*state.camera, right, up, forward);
        const DirectX::XMFLOAT3& d = state.dollyTarget;
        state.base.position.x += (right.x * d.x + up.x * d.y + forward.x * d.z) * k;
        state.base.position.y += (right.y * d.x + up.y * d.y + forward.y * d.z) * k;
        state.base.position.z += (right.z * d.x + up.z * d.y + forward.z * d.z) * k;
    }
    state.dollyTarget = {0.0f, 0.0f, 0.0f};
    state.dollyTime = 0.0f;
    state.dollyT = 0.0f;
}

void Views::Shake(float amount, float seconds) {
    ViewsState& state = State();
    if (amount <= 0.0f || seconds <= 0.0f) return;
    // Una sacudida nueva REEMPLAZA a la anterior, igual que el original mata la
    // que hubiera: dos sumadas en el climax darian un salto del doble de lo que
    // nadie escribio.
    state.shakeAmount = amount;
    state.shakeTime = seconds;
    state.shakeT = 0.0f;
    state.shakeStep = 0.0f;
}

void Views::Update(float deltaSeconds) {
    ViewsState& state = State();
    if (!state.camera || !state.hasBase) return;

    if (state.dollyTime > 0.0f) {
        state.dollyT = std::min(state.dollyT + deltaSeconds, state.dollyTime);
    }

    if (state.shakeAmount > 0.0f) {
        state.shakeT += deltaSeconds;
        if (state.shakeT >= state.shakeTime) {
            state.shakeAmount = 0.0f;
            state.shakeOffset = {0.0f, 0.0f, 0.0f};
        } else {
            // A SALTOS DE 0,03 s, NO CADA FRAME. Es lo que hace el original (una
            // llamada cada 30 ms) y la diferencia se ve: a 120 fps una sacudida
            // que cambia cada frame es ruido de alta frecuencia que se lee como
            // un renderer roto, no como un golpe.
            state.shakeStep -= deltaSeconds;
            if (state.shakeStep <= 0.0f) {
                state.shakeStep = 0.03f;
                const float decay = 1.0f - state.shakeT / state.shakeTime;
                DirectX::XMFLOAT3 right{1.0f, 0.0f, 0.0f}, up{0.0f, 1.0f, 0.0f}, forward{0.0f, 0.0f, 1.0f};
                CameraAxes(*state.camera, right, up, forward);
                // En el plano de la PANTALLA, que es lo que hacen h_offset y
                // v_offset en Godot: una sacudida hacia adelante no se ve.
                const float x = Signed01() * state.shakeAmount * decay;
                const float y = Signed01() * state.shakeAmount * decay;
                state.shakeOffset = {right.x * x + up.x * y, right.y * x + up.y * y,
                                     right.z * x + up.z * y};
            }
        }
    }

    Apply();
}

float Views::OffsetFromView() {
    ViewsState& state = State();
    if (!state.camera || !state.hasBase) return 0.0f;
    const float dx = state.camera->transform.position[0] - state.base.position.x;
    const float dy = state.camera->transform.position[1] - state.base.position.y;
    const float dz = state.camera->transform.position[2] - state.base.position.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

const std::string& Views::Current() { return State().current; }
const std::string& Views::Home() { return State().home; }
bool Views::AtHome() { return State().current == State().home; }

} // namespace anomaly

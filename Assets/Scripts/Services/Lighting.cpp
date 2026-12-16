#include "Lighting.h"

#include "Fans.h"
#include "Sfx.h"

#include "Lasers.h"
#include "OutsidePower.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/GameTime.h"
#include "Engine/Gameplay/Tween.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace strace;

namespace anomaly {

namespace {

// De donde cuelgan los tubos y los rebotes de la sala. Es el mismo nodo que el
// `room_lights` del original.
constexpr const char* kRoomLightsPath = "RoomLights";

// Los @export del original (`shield_outside_level`, `shield_laser_light`,
// `blackout_laser_light`). El de los ventiladores no tiene a quien aplicarse
// todavia.
constexpr float kShieldOutsideLevel = 0.45f;
constexpr float kShieldLaserLight = 0.55f;
constexpr float kBlackoutLaserLight = 0.15f;

// Cuanto se espera entre un tubo y el siguiente al apagarlos. Es lo que hace
// que el apagon se lea como una CASCADA y no como un interruptor: con cero, las
// cinco luces se van en el mismo frame y no hay nada que ver.
constexpr float kBreakerGap = 0.28f;

// Lo que tarda el exterior en apagarse por filas, detras de la sala.
constexpr float kOutsideShutdown = 2.4f;

struct State {
    std::vector<GameObject*> room;
    std::vector<float> full; // la intensidad de la escena de cada una
    GameObject* owner = nullptr;
    bool dimmed = false;
    bool blackedOut = false;

    // Hay un tiron de luz en curso. Hace falta un candado y no una cola: dos
    // tirones encimados capturarian el uno la luz a medio parpadear del otro y
    // la devolverian a ese valor, asi que la sala se iria apagando sola a lo
    // largo de un derretimiento. El segundo tiron se descarta - se pide uno cada
    // varios segundos, y perder el que cae encima de otro no se ve.
    bool flickering = false;

    // La alarma (ver Lighting.h).
    bool alarm = false;
    int alarmGen = 0;
    float flickerMul = 1.0f;
    std::vector<DirectX::XMFLOAT3> colors; // el color de la escena de cada una
};

State& Get() {
    static State state;
    return state;
}

// Todas las luces del subarbol. Se recorre entero y no solo los hijos directos
// porque el original hace `find_children("*", "Light3D", true, false)` - y
// porque buscar solo entre los hijos directos es exactamente el error que dejo
// las luces de los emisores sin usar durante todo R4.
void CollectLights(GameObject& node, std::vector<GameObject*>& out) {
    for (const auto& child : node.children) {
        if (!child) continue;
        if (child->light.has_value()) out.push_back(child.get());
        CollectLights(*child, out);
    }
}

void SetRoom(size_t index, float factor) {
    State& state = Get();
    if (index >= state.room.size() || !state.room[index]->light) return;
    state.room[index]->light->intensity = state.full[index] * factor;
}

// El tiron de un tubo que se va: cae, se resiste, y se apaga. Son los mismos
// tres pasos del original, y no son decoracion - un tubo que pasa de 0,7 a 0 en
// un frame no se lee como que alguien bajo una llave.
Co BreakerOff(size_t index) {
    static constexpr float kSteps[][2] = {{0.3f, 0.05f}, {0.8f, 0.05f}, {0.0f, 0.0f}};
    for (const auto& step : kSteps) {
        SetRoom(index, step[0]);
        if (step[1] > 0.0f) co_await WaitSeconds(step[1]);
    }
}

// Y el de uno que vuelve: cinco pasos, que es un arranque de fluorescente.
Co BreakerOn(size_t index, float factor) {
    static constexpr float kSteps[] = {0.8f, 0.2f, 1.0f, 0.5f, 1.0f};
    for (const float step : kSteps) {
        SetRoom(index, step * factor);
        co_await WaitSeconds(0.05f);
    }
    SetRoom(index, factor);
}

} // namespace

void Lighting::Install(GameObject* owner) {
    State& state = Get();
    state.owner = owner;
    state.room.clear();
    state.full.clear();
    state.dimmed = false;
    state.blackedOut = false;
    // Y el candado del tiron, que si no una partida cortada a mitad de un
    // parpadeo dejaria el siguiente Play sin parpadeos para siempre.
    state.flickering = false;

    GameObject* root = FindByPath(SceneService::MutableRoots(), kRoomLightsPath);
    if (!root) {
        Log::Warn(L"[r5] no se encontro RoomLights: la sala no se puede apagar ni encender");
        return;
    }
    CollectLights(*root, state.room);
    state.full.reserve(state.room.size());
    for (const GameObject* light : state.room) state.full.push_back(light->light->intensity);
    state.colors.clear();
    for (const GameObject* light : state.room) state.colors.push_back(light->light->color);
    state.alarm = false;
    ++state.alarmGen;
    state.flickerMul = 1.0f;

    // Y a su valor entero: el Editor clona el arbol para cada Play, asi que
    // esto casi siempre no hace nada - pero "casi siempre" no es "siempre", y
    // un host que reusara el arbol empezaria la segunda partida a oscuras.
    for (size_t i = 0; i < state.room.size(); ++i) SetRoom(i, 1.0f);

    Log::Info(L"[r5] luces de la sala: " + std::to_wstring(state.room.size()));
}

Co Lighting::DimForShield(float seconds) {
    Get().dimmed = true;

    // Los emisores primero y sin esperar: son siete tweens que corren en
    // paralelo con el del exterior. En el original es lo mismo - un bucle y
    // despues la llamada al exterior - y el orden importa poco, pero esperar al
    // exterior antes de tocarlos haria que la sala se oscureciera en dos
    // tiempos.
    for (Laser* laser : Lasers::All()) laser->SetLightScale(kShieldLaserLight, seconds);

    Log::Info(L"[r5] luces: el exterior baja al 45% y los emisores al 55%");
    co_await OutsidePower::FadeLevel(kShieldOutsideLevel, seconds);
}

Co Lighting::Blackout() {
    State& state = Get();
    state.blackedOut = true;
    // La alarma se calla: una sala a oscuras no late.
    state.alarm = false;
    ++state.alarmGen;
    // Las aspas pierden su brillo propio: en el apagon no hay luz que reflejen.
    Fans::SetSelfLight(0.0f);

    // LOS EMISORES NO SE APAGAN, SE ATENUAN. Son lo unico que queda encendido
    // durante la compresion gravitatoria, y es lo que hace que la escena no sea
    // negra antes de que nazca el agujero negro.
    for (Laser* laser : Lasers::All()) {
        laser->SetLightScale(kBlackoutLaserLight, 3.0f);
        laser->ChargeUp(0.85f, 3.0f);
    }

    Log::Info(L"[r5] apagon: " + std::to_wstring(state.room.size()) +
              L" tubos de la sala, y despues el exterior");

    // La sala, uno por uno. Se espera entre medio: la cascada ES el efecto.
    for (size_t i = 0; i < state.room.size(); ++i) {
        Sfx::Play("breaker_off", -4.0f, Sfx::Rand(0.95f, 1.1f));
        StartCoroutine(BreakerOff(i), state.owner);
        co_await WaitSeconds(kBreakerGap);
    }

    // Y el exterior detras, por filas. Va despues y no a la vez porque el
    // exterior se ve por el ventanal: apagandolo primero, la sala se quedaria
    // iluminada sobre un fondo ya negro, que es el orden al reves.
    co_await OutsidePower::ShutDown(kOutsideShutdown);

    // EL AMBIENTE GLOBAL NO SE PUEDE BAJAR (ver Lighting.h). Aqui es donde iria,
    // y aqui es donde se nota que falta.
}

Co Lighting::RoomOn(float factor) {
    State& state = Get();
    state.blackedOut = false;

    // Todos a la vez, no en cascada: encender es un solo gesto - alguien subio
    // la llave - y apagar es cinco. En el original es la misma asimetria.
    std::vector<Co> ramas;
    ramas.reserve(state.room.size());
    for (size_t i = 0; i < state.room.size(); ++i) ramas.push_back(BreakerOn(i, factor));
    Sfx::Play("lights_on", -6.0f);
    Log::Info(L"[r5] vuelve la sala al " + std::to_wstring(static_cast<int>(factor * 100.0f)) + L"%");
    co_await WhenAll(std::move(ramas));
}

namespace {

// El latido de la alarma: cada `period` la sala salta al 90% y cae con una
// curva exponencial al 8%. Un tween en bucle en el original; aqui una
// corrutina que se calla sola cuando otra alarma (o apagarla) sube la
// generacion.
Co AlarmLoop(int gen, float period) {
    State& state = Get();
    float t = 0.0f;
    while (state.alarm && state.alarmGen == gen) {
        const float k = 1.0f - std::fmod(t, period) / period;
        const float e = EaseValue(Transition::Expo, Easing::Out, 1.0f - k);
        const float level = (0.9f + (0.08f - 0.9f) * e) * state.flickerMul;
        for (size_t i = 0; i < state.room.size(); ++i) {
            if (!state.room[i]->light) continue;
            state.room[i]->light->color = {1.0f, 0.08f, 0.05f};
            state.room[i]->light->intensity = state.full[i] * level;
        }
        co_await NextFrame();
        t += GameTime::Delta();
    }
}

Co FlickerMul(float strength) {
    State& state = Get();
    const float steps[][2] = {{1.0f + 0.8f * strength, 0.03f}, {0.05f, 0.06f}, {0.7f, 0.05f}, {0.15f, 0.05f},
                              {1.0f, 0.25f}};
    for (const auto& step : steps) {
        state.flickerMul = step[0];
        co_await WaitSeconds(step[1]);
    }
    state.flickerMul = 1.0f;
}

} // namespace

void Lighting::Alarm(bool on, float period) {
    State& state = Get();
    ++state.alarmGen;
    state.alarm = on;
    if (on) {
        StartCoroutine(AlarmLoop(state.alarmGen, std::max(period, 0.05f)), state.owner);
        return;
    }
    state.flickerMul = 1.0f;
    for (size_t i = 0; i < state.room.size(); ++i) {
        if (!state.room[i]->light) continue;
        if (i < state.colors.size()) state.room[i]->light->color = state.colors[i];
        state.room[i]->light->intensity = state.full[i] * 0.75f;
    }
}

bool Lighting::AlarmOn() { return Get().alarm; }

void Lighting::SetRoomFactor(float factor) {
    State& state = Get();
    for (size_t i = 0; i < state.room.size(); ++i) {
        if (state.room[i]->light) state.room[i]->light->intensity = state.full[i] * factor;
    }
}

void Lighting::RestoreForTest(float total) {
    State& state = Get();
    float full = 0.0f;
    for (float f : state.full) full += f;
    const float k = full > 0.0f ? total / full : 0.0f;
    for (size_t i = 0; i < state.room.size(); ++i) {
        if (state.room[i]->light) state.room[i]->light->intensity = state.full[i] * k;
    }
}

Co Lighting::Flicker(float strength) {
    State& state = Get();
    if (state.alarm) {
        co_await FlickerMul(strength);
        co_return;
    }
    if (state.flickering || state.room.empty()) co_return;
    state.flickering = true;

    // SE CAPTURA LO QUE HAY, no `full`. Un tiron puede caer con la sala al 75%
    // (despues de `RoomOn`), atenuada por el escudo o a oscuras, y devolverla al
    // 100% la encenderia de golpe - o sea el parpadeo arreglaria el apagon. Lo
    // que la sala tiene que hacer es volver a donde estaba.
    std::vector<float> before;
    before.reserve(state.room.size());
    for (const GameObject* light : state.room) {
        before.push_back(light->light ? light->light->intensity : 0.0f);
    }

    // Los cinco escalones del original. El primero es el destello, y es el unico
    // que `strength` estira.
    const float steps[][2] = {{1.0f + 0.8f * strength, 0.03f},
                              {0.05f, 0.06f},
                              {0.7f, 0.05f},
                              {0.15f, 0.05f},
                              {1.0f, 0.25f}};
    for (const auto& step : steps) {
        for (size_t i = 0; i < state.room.size(); ++i) {
            if (state.room[i]->light) state.room[i]->light->intensity = before[i] * step[0];
        }
        co_await WaitSeconds(step[1]);
    }

    // Y devolver EXACTAMENTE lo capturado, no `before[i] * 1.0f`: el ultimo
    // escalon ya multiplica por uno, pero dejarlo implicito es como un tiron
    // acaba corriendo la luz un 0,1% cada vez que pasa.
    for (size_t i = 0; i < state.room.size(); ++i) {
        if (state.room[i]->light) state.room[i]->light->intensity = before[i];
    }
    state.flickering = false;
}

bool Lighting::Dimmed() { return Get().dimmed; }
bool Lighting::BlackedOut() { return Get().blackedOut; }
int Lighting::RoomLightCount() { return static_cast<int>(Get().room.size()); }

float Lighting::RoomLightTotal() {
    float total = 0.0f;
    for (const GameObject* light : Get().room) {
        if (light->light) total += light->light->intensity;
    }
    return total;
}

float Lighting::RoomLightFull() {
    float total = 0.0f;
    for (const float value : Get().full) total += value;
    return total;
}

} // namespace anomaly

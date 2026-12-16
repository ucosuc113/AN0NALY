#include "OutsidePower.h"
#include "Sfx.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/GameTime.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Gameplay/Tween.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"

#include <algorithm>
#include <random>
#include <utility>
#include <cmath>
#include <string>
#include <vector>

using namespace strace;

namespace anomaly {

namespace {

// De donde cuelgan las luces del exterior.
constexpr const char* kLightsPath = "Outside/OutsideLights";

// Cuanto tarda el frente en bajar de arriba abajo.
constexpr float kSweepSeconds = 2.6f;

// Las luces se encienden a esta fraccion de lo que dice la escena. Es el
// `light_intensity` del original: el exterior a plena potencia encandila y no
// deja ver el escudo, que es lo que el jugador tiene que estar mirando.
constexpr float kLightIntensity = 0.45f;

// Dos luces a menos de esto de altura son la misma FILA. El original redondea
// la Y a un decimo; aqui es lo mismo dicho al derecho.
constexpr float kRowTolerance = 0.05f;

struct Row {
    float y = 0.0f;
    std::vector<GameObject*> lights;
    std::vector<float> target; // intensidad a la que cada una tiene que llegar
    bool on = false;
    float factor = 0.0f;
};

struct State {
    std::vector<Row> rows;
    bool installed = false;
    bool on = false;
    // El color de la escena de cada luz, para volver de la emergencia.
    std::vector<std::pair<GameObject*, DirectX::XMFLOAT3>> baseColor;
    GameObject* owner = nullptr;
};

State& Get() {
    static State state;
    return state;
}

void SetRow(Row& row, float factor) {
    row.factor = factor;
    for (size_t i = 0; i < row.lights.size(); ++i) {
        if (row.lights[i]->light) row.lights[i]->light->intensity = row.target[i] * factor;
    }
}

// Los tirones de un tubo al prender: se pasa, cae, vuelve y queda fija. No es
// decoracion - es lo que hace que una fila de luces se lea como algo que
// alguien ENCENDIO y no como un valor que cambio.
Co FlickerOn(Row* row) {
    static constexpr float kSteps[][2] = {{1.2f, 0.05f}, {0.1f, 0.06f}, {0.8f, 0.04f},
                                          {0.3f, 0.05f}, {1.0f, 0.0f}};
    Sfx::Play("flood_on", -2.0f, Sfx::Rand(0.92f, 1.05f));
    for (const auto& step : kSteps) {
        SetRow(*row, step[0]);
        if (step[1] > 0.0f) co_await WaitSeconds(step[1]);
    }
}

// El frente que baja. Named y no una lambda invocada al vuelo: una lambda
// corrutina que se destruye en cuanto devuelve su `Co` deja el cuerpo mirando a
// un objeto muerto, y con captura vacia funciona por casualidad.
Co SweepFront(float* front, float to) {
    co_await TweenTo(front, to, kSweepSeconds).Trans(Transition::Sine).Ease(Easing::InOut);
}

Co FlickerOff(Row* row) {
    static constexpr float kSteps[][2] = {{0.4f, 0.04f}, {0.9f, 0.05f}, {0.0f, 0.0f}};
    for (const auto& step : kSteps) {
        SetRow(*row, step[0]);
        if (step[1] > 0.0f) co_await WaitSeconds(step[1]);
    }
}

// El fundido de nivel de TODAS las filas a la vez.
//
// Integra el tiempo a mano en vez de tirar un `TweenTo` por fila, y no es
// capricho: un tween escribe en una direccion de memoria, y lo que hay que
// mover aqui no es un numero sino el FACTOR de una fila, que solo llega a las
// luces pasando por `SetRow`. Un tween sobre `row.factor` cambiaria el numero y
// dejaria las luces donde estaban.
Co FadeRows(float to, float seconds) {
    State& state = Get();
    std::vector<float> from;
    from.reserve(state.rows.size());
    for (const Row& row : state.rows) from.push_back(row.factor);

    float t = 0.0f;
    while (t < seconds) {
        t += GameTime::Delta();
        const float k = EaseValue(Transition::Sine, Easing::InOut, std::min(t / seconds, 1.0f));
        for (size_t i = 0; i < state.rows.size(); ++i) {
            SetRow(state.rows[i], from[i] + (to - from[i]) * k);
        }
        co_await NextFrame();
    }
    // El valor exacto al final: un fundido que termina en 0,4499 deja el
    // exterior a un pelo de donde tenia que estar, y la siguiente medida lo
    // encuentra "casi".
    for (Row& row : state.rows) SetRow(row, to);
}

} // namespace

void OutsidePower::Install() {
    State& state = Get();
    state.rows.clear();
    state.baseColor.clear();
    state.on = false;
    state.installed = false;

    GameObject* root = FindByPath(SceneService::MutableRoots(), kLightsPath);
    if (!root) {
        Log::Warn(L"[r4] no se encontro Outside/OutsideLights: el exterior se queda como este");
        return;
    }

    // Por filas, y la fila la decide la ALTURA en el mundo. En el original es
    // lo mismo: las luces se llaman Strip*_Top y Strip*_Bottom, pero agruparlas
    // por nombre ataria el efecto a como estan bautizadas, y el frente que baja
    // es geometrico - tiene que prender lo que va pasando, se llame como se
    // llame.
    for (const auto& child : root->children) {
        if (!child || !child->light) continue;
        const float y = ComputeWorldPosition(*child).y;

        Row* found = nullptr;
        for (Row& row : state.rows) {
            if (std::fabs(row.y - y) <= kRowTolerance) {
                found = &row;
                break;
            }
        }
        if (!found) {
            state.rows.push_back(Row{y, {}, {}, false, 0.0f});
            found = &state.rows.back();
        }
        found->lights.push_back(child.get());
        found->target.push_back(child->light->intensity * kLightIntensity);
        child->light->intensity = 0.0f;
    }

    // De arriba hacia abajo, que es el orden en que el frente las va a alcanzar.
    std::sort(state.rows.begin(), state.rows.end(),
              [](const Row& a, const Row& b) { return a.y > b.y; });

    state.installed = true;
    Log::Info(L"[r4] exterior apagado: " + std::to_wstring(state.rows.size()) + L" filas, " +
              std::to_wstring(LightCount()) + L" luces");
}

Co OutsidePower::PowerOn() {
    State& state = Get();
    if (!state.installed || state.rows.empty()) co_return;

    const float top = state.rows.front().y;
    const float bottom = state.rows.back().y;

    // El frente baja con una curva suave. Va un poco mas arriba del tope y un
    // poco mas abajo del fondo para que la primera y la ultima fila no prendan
    // exactamente en el instante 0 y en el ultimo.
    float front = top + 0.05f;
    StartCoroutine(SweepFront(&front, bottom - 0.3f));

    // Mientras baja, cada fila que el frente cruza se enciende. El bucle mira
    // el frente en vez de programar tiempos por fila: asi el ritmo sale de
    // DONDE estan las luces, y mover una en el editor mueve cuando prende.
    while (front > bottom - 0.3f + 0.001f) {
        for (Row& row : state.rows) {
            if (!row.on && front <= row.y) {
                row.on = true;
                StartCoroutine(FlickerOn(&row));
            }
        }
        co_await NextFrame();
    }

    // Las que el frente no llego a cruzar por redondeo.
    for (Row& row : state.rows) {
        if (!row.on) {
            row.on = true;
            StartCoroutine(FlickerOn(&row));
        }
    }
    state.on = true;
}

namespace {

Co EmergencyRow(Row* row, bool on, float delay) {
    co_await WaitSeconds(delay);
    if (on) {
        for (const auto& step : {std::pair<float, float>{0.6f, 0.05f}, {0.1f, 0.07f}, {1.1f, 0.0f}}) {
            SetRow(*row, step.first);
            if (step.second > 0.0f) co_await WaitSeconds(step.second);
        }
    } else {
        SetRow(*row, 1.1f * 0.4f);
        co_await WaitSeconds(0.05f);
        SetRow(*row, 0.0f);
    }
}

} // namespace

void OutsidePower::Emergency(bool on) {
    State& state = Get();
    if (!state.installed) return;
    std::mt19937 rng(on ? 33u : 34u);
    for (Row& row : state.rows) {
        for (GameObject* l : row.lights) {
            if (!l->light) continue;
            auto it = std::find_if(state.baseColor.begin(), state.baseColor.end(),
                                   [l](const auto& p) { return p.first == l; });
            if (it == state.baseColor.end()) {
                state.baseColor.push_back({l, l->light->color});
                it = state.baseColor.end() - 1;
            }
            l->light->color = on ? DirectX::XMFLOAT3{1.0f, 0.16f, 0.08f} : it->second;
            if (!on) l->active = true;
        }
        StartCoroutine(EmergencyRow(&row, on, std::uniform_real_distribution<float>(0.0f, 0.5f)(rng)));
    }
    Sfx::Play("breaker_off", -4.0f, on ? 1.3f : 0.8f);
}

Co OutsidePower::ShutDown(float seconds) {
    State& state = Get();
    if (!state.installed || state.rows.empty()) co_return;

    const float step = seconds / static_cast<float>(state.rows.size() + 1);
    // De abajo hacia arriba: el apagon sube.
    for (auto it = state.rows.rbegin(); it != state.rows.rend(); ++it) {
        if (!it->on) continue;
        it->on = false;
        Sfx::Play("breaker_off", -3.0f, Sfx::Rand(0.9f, 1.05f));
        StartCoroutine(FlickerOff(&(*it)));
        co_await WaitSeconds(step);
    }
    Sfx::Play("breaker_off", 0.0f, 0.8f);
    state.on = false;
}

Co OutsidePower::FadeLevel(float level, float seconds) {
    State& state = Get();
    if (!state.installed || state.rows.empty()) co_return;
    if (seconds <= 0.0f) {
        for (Row& row : state.rows) SetRow(row, level);
        co_return;
    }
    co_await FadeRows(level, seconds);
}

float OutsidePower::Level() {
    const State& state = Get();
    if (state.rows.empty()) return 0.0f;
    // El de la primera fila: todas van juntas desde que `FadeLevel` existe, y
    // devolver un promedio esconderia el caso en que no fueran - que seria un
    // bug, no un estado.
    return state.rows.front().factor;
}

int OutsidePower::RowCount() { return static_cast<int>(Get().rows.size()); }

int OutsidePower::LightCount() {
    int n = 0;
    for (const Row& row : Get().rows) n += static_cast<int>(row.lights.size());
    return n;
}

bool OutsidePower::On() { return Get().on; }

} // namespace anomaly

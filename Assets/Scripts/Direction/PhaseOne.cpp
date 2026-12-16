// Fase 1 (boton 01): la secuencia de arranque. Port de
// `Proyectos godot/AN0MALY/scripts/phase_one.gd`.
//
//   corte al ventanal -> franjas de cine y subtitulo
//   el exterior se enciende de arriba abajo
//   salen los lasers laterales, escalonados; cada golpe sacude la camara
//   se despliega la matriz diagonal
//   ignicion -> "EMITTERS ONLINE"
//   corte a la sala: se encienden los monitores, uno tras otro
//   salen las franjas -> vuelta al panel -> fase completa
//
// ESTO ES LO QUE REEMPLAZA AL PLACEHOLDER. Hasta aqui, apretar el boton 01
// esperaba dos segundos y completaba la fase (ver ControlPanel: las fases con
// secuencia propia se registran con `RegisterPhase` y se completan solas). Este
// script es esa secuencia, y `RegisterPhase(1)` es lo que apaga el temporizador.
//
// LO QUE FALTA, Y SE NOTA
//
//   - Los LASERS. `laser_emitter.gd` son 809 lineas y la mayor parte es la bola
//     de plasma: materiales de shader POR INSTANCIA, que el motor no tiene (es
//     el mismo hueco que deja blanca la carcasa de un monitor). Su maquina de
//     estados y su movimiento si se pueden portar, y van a entrar aqui donde
//     estan los subtitulos que los anuncian.
//   - El ENCENDIDO DEL EXTERIOR (`outside_power.gd`) y el empuje de camara
//     (`views.dolly`) y la sacudida (`views.shake`).
//
// Se porta igual y no se espera a tenerlo todo, porque lo que esta es lo que
// da la FORMA de la secuencia: los tiempos, el orden de los cortes y el momento
// en que cada sistema se enciende. Eso es lo que hay que poder mirar y ajustar,
// y lo que decide si los pedazos que faltan entran bien cuando lleguen.

#include "../Services/CinematicBars.h"
#include "../Services/GameWorld.h"
#include "../Services/Lasers.h"
#include "../Services/OutsidePower.h"
#include "../Services/Monitors.h"
#include "../Services/Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"

#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;

namespace {

constexpr int kPhase = 1;

// Los monitores se encienden en el orden en que el jugador los mira.
const char* const kMonitorPaths[] = {
    "MapAnomalyPlayerRoom/MonitorIzq",
    "MapAnomalyPlayerRoom/MonitorCentral",
    "MapAnomalyPlayerRoom/MonitorDer",
};

// Un emisor, con su retraso. Es el `_one` del original.
Co RiseAfter(Laser* laser, float delay) {
    co_await WaitSeconds(delay);
    co_await laser->Rise();
}

Co IgniteAfter(Laser* laser, float delay) {
    co_await WaitSeconds(delay);
    co_await laser->Ignite();
}

// Todos los del grupo, escalonados, y se espera a que terminen TODOS. El
// escalonado es lo que hace que la fila se lea como una fila y no como un solo
// movimiento; `WhenAll` es lo que hace que la secuencia no siga hasta que el
// ultimo se trabe.
Co RiseAll(const std::vector<Laser*>& group, float stagger) {
    std::vector<Co> ramas;
    ramas.reserve(group.size());
    for (size_t i = 0; i < group.size(); ++i) {
        ramas.push_back(RiseAfter(group[i], static_cast<float>(i) * stagger));
    }
    co_await WhenAll(std::move(ramas));
}

Co IgniteAll(const std::vector<Laser*>& group, float stagger) {
    std::vector<Co> ramas;
    ramas.reserve(group.size());
    for (size_t i = 0; i < group.size(); ++i) {
        ramas.push_back(IgniteAfter(group[i], static_cast<float>(i) * stagger));
    }
    co_await WhenAll(std::move(ramas));
}

Co Sequence(const GameObject* owner) {
    ControlPanel& panel = GameWorld::Panel();
    ReactorSim& sim = GameWorld::Sim();
    (void)owner;

    // Deja ver el boton hundiendose antes del corte.
    co_await WaitSeconds(0.45f);

    Views::SetCinematic(true);
    Views::GoTo("Window");
    co_await CinematicBars::Show("PHASE 01 // PLASMA INJECTION");
    co_await WaitSeconds(0.9f);

    co_await OutsidePower::PowerOn();
    co_await WaitSeconds(0.7f);

    co_await CinematicBars::Type("LATERAL EMITTERS // DEPLOY", CinematicBars::TextColor());
    co_await RiseAll(Lasers::Lateral(), 0.45f);

    co_await CinematicBars::Type("DIAGONAL ARRAY // DEPLOY", CinematicBars::TextColor());
    co_await WaitSeconds(0.3f);
    co_await RiseAll(Lasers::Diagonal(), 0.3f);

    co_await CinematicBars::Type("EMITTERS LOCKED // IGNITION", CinematicBars::TextColor());
    co_await WaitSeconds(0.6f);

    // El momento exacto en que la simulacion empieza a contar. Va ANTES de la
    // ignicion visual a proposito: en el original tambien, porque los lasers
    // tardan en llegar a su potencia y el jugador tiene que ver el numero
    // subiendo mientras se encienden.
    sim.lasersOnline = true;
    co_await IgniteAll(Lasers::Lateral(), 0.35f);
    co_await WaitSeconds(0.2f);
    co_await IgniteAll(Lasers::Diagonal(), 0.22f);

    co_await CinematicBars::Type("EMITTERS ONLINE", CinematicBars::OkColor());
    co_await WaitSeconds(2.2f);

    // Telemetria: los monitores de la sala, uno tras otro.
    co_await CinematicBars::Type("TELEMETRY // LINK", CinematicBars::TextColor());
    Views::GoTo("Room");
    co_await WaitSeconds(0.5f);

    int encendidos = 0;
    for (const char* path : kMonitorPaths) {
        const GameObject* monitor = FindByPath(SceneService::Roots(), path);
        if (Powerable* screen = Monitors::Find(monitor)) {
            screen->PowerOn();
            ++encendidos;
        }
        // La espera va aunque ese monitor no tenga pantalla portada: el ritmo
        // de la secuencia es del guion, no de cuanto se haya migrado.
        co_await WaitSeconds(0.45f);
    }
    Log::Info(L"[r4] telemetria: " + std::to_wstring(encendidos) + L" de 3 monitores encendidos");

    co_await WaitSeconds(2.4f);
    co_await CinematicBars::Type("TELEMETRY ONLINE", CinematicBars::OkColor());
    co_await WaitSeconds(1.4f);

    co_await CinematicBars::Hide();
    Views::SetCinematic(false);
    Views::GoTo("Panel");
    panel.CompletePhase(kPhase);
}

} // namespace

class PhaseOne : public IScript {
public:
    void OnStart() override {
        ControlPanel& panel = GameWorld::Panel();

        // Esta fase la completa su secuencia, no el temporizador.
        panel.RegisterPhase(kPhase);
        panel.phaseStarted.Connect([this](int phase) {
            if (phase != kPhase) return;
            StartCoroutine(Sequence(gameObject), gameObject);
        });
        Log::Info(L"[r4] secuencia de la fase 1 registrada");
    }
};

STRACE_REGISTER_SCRIPT(PhaseOne)

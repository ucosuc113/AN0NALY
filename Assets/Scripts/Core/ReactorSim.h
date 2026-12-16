#pragma once

// La simulacion del reactor. Port de
// `Proyectos godot/AN0MALY/scripts/reactor_sim.gd`.
//
// Convierte las palancas (ControlPanel) y las fases en los numeros que
// muestran los monitores (y, despues, en lo que le pasa al agujero negro y en
// los finales).
//
// Cada sistema tiene un objetivo (lo que pide la palanca) y un valor real que
// lo sigue con inercia: el jugador ve venir las consecuencias.
//
//   route       caudal de refrigerante: si el jugador deja cortado el tablero
//               de reles durante el derretimiento, el escudo se queda sin
//               refrigeracion y se degrada mucho mas rapido
//   lasers      potencia lateral / diagonal (fase 1)
//   fans        velocidad de los ventiladores (fase 1)
//   injection   inyeccion de plasma (fase 1)
//   temp        temperatura del nucleo. Los lasers la suben y la refrigeracion
//               la baja, pero el refrigerante del escudo es CRIOGENICO: con
//               caudal alto y los lasers bajos empuja el nucleo por debajo del
//               ambiente, hasta kCryoFloor. Esa es la competencia real entre
//               las palancas de energia y las de frio, y es lo que leen los
//               finales: nadie mira en que numero quedo una palanca, miran la
//               temperatura.
//   shield      densidad, estres, integridad, refrigeracion (fase 2)
//   core/disc   masa, giro, carga, desalineacion, disco de acrecion (fase 3)
//
// Los valores son de ciencia ficcion: sirven para leer tendencias, no para
// hacer cuentas.
//
// SIN EL MOTOR, A PROPOSITO (regla 2 de docs/01-arquitectura.md). Todo lo que
// necesita es un `delta` y un ControlPanel del que leer niveles, asi que una
// partida entera se puede simular con un `for` y comprobar contra el final que
// deberia salir - que es la prueba que docs/01 promete y la razon de que esto
// no sea un script.

#include "ControlPanel.h"
#include "CoolantGrid.h"

#include <array>
#include <deque>

namespace anomaly {

enum class ReactorStatus {
    Standby,
    EmittersOnline,
    ShieldForming,
    ShieldStable,
    SingularityForming,
    SingularityStable,
    ShieldDegrading,
    CoreOverheat,
    CoreSupercooled,
    Critical,
    Meltdown,
    Stabilizing,
    CryoLock,
};

// El texto que el panel muestra ("SHIELD DEGRADING"). Es el mismo que el
// StringName de Godot: lo leen los monitores y las capturas del juego.
const char* ReactorStatusName(ReactorStatus status);

// Una muestra de la grafica del monitor izquierdo, normalizada 0..1:
// lateral, diagonal, temperatura, refrigeracion.
struct HistorySample {
    float lateral = 0.0f;
    float diagonal = 0.0f;
    float temp = 0.0f;
    float coolant = 0.0f;
};

class ReactorSim {
public:
    explicit ReactorSim(const ControlPanel* panel = nullptr) : m_panel(panel) { Reset(); }

    void SetPanel(const ControlPanel* panel) { m_panel = panel; }
    void Reset();

    // Una vez por frame, con el delta del JUEGO (recortado). Ver GameTime.
    void Tick(float deltaSeconds);

    // Las fases encienden sistemas. Lo llama quien oye phaseCompleted.
    void OnPhaseCompleted(int phase);

    // Vacia las reservas sobre el nucleo. Irreversible.
    //
    // `holds` = el golpe alcanzo: el nucleo se va al fondo y se queda ahi. Si
    // no alcanzo, el frenazo sube y se agota, y despues no queda nada.
    void Purge(float seconds, bool holds);

    ReactorStatus Status() const { return m_status; }
    // Nivel de alarma del estado: 0 normal, 1 aviso, 2 critico.
    int Alarm() const;

    const std::deque<HistorySample>& History() const { return m_history; }

    Event<ReactorStatus> statusChanged;

    // --- Sistemas activos (los encienden las fases) -----------------------
    bool lasersOnline = false;
    bool shieldOnline = false;
    bool singularityOnline = false;
    // Fase 2 en curso: el escudo existe pero todavia se esta formando.
    bool shieldForming = false;
    // Fase 3 en curso: la singularidad se esta formando (antes del drop).
    bool singularityForming = false;

    // --- Crisis (las maneja el director de crisis, R6) --------------------
    // 0..1: derretimiento en curso (calor, inestabilidad y escudo que cede).
    float meltdown = 0.0f;
    // Segundos hasta el punto de no retorno (-1 = sin cuenta regresiva).
    float meltdownEta = -1.0f;
    // 0..1: estabilizacion forzada (lleva todo a valores seguros).
    float stabilizing = 0.0f;
    // 0..1: congelamiento criogenico.
    float frozen = 0.0f;

    // El tablero de reles del refrigerante (`CoolantGrid`). Opcional, como en
    // el original: sin tablero, o con el tablero fuera de juego, la ruta esta
    // entera. Lo ata `GameWorld`; una prueba de `Core` puede pasarle uno propio.
    void SetRouting(const CoolantGrid* grid) { m_routing = grid; }
    const CoolantGrid* Routing() const { return m_routing; }

    // --- Valores (objetivo / real) ----------------------------------------
    float latGoal = 0.0f;
    float latPower = 0.0f;
    float diaGoal = 0.0f;
    float diaPower = 0.0f;
    float fanGoal = 0.0f;
    float fanRpm = 0.0f;
    float injection = 0.0f;
    float temp = 22.0f;
    float coolant = 0.0f;
    // 0..1: cuanto refrigerante llega de verdad (1 = ruta entera).
    float route = 1.0f;
    // El boton criogenico vacio las reservas sobre el nucleo. No tiene vuelta:
    // desde aqui no queda refrigerante NI se pueden volver a encender los
    // ventiladores (por lore, el liquido que los mueve se fue todo).
    bool purged = false;
    float purgeT = 0.0f;
    float purgeTime = 30.0f;
    bool quenchHolds = true;

    float shieldDensity = 0.0f;
    float shieldStress = 0.0f;
    float shieldIntegrity = 100.0f;
    float discSaturation = 0.0f;
    float discTemp = 0.0f;
    float discSpin = 0.0f;
    float coreMass = 0.0f;
    float coreSpin = 0.0f;
    float coreCharge = 0.0f;
    float coreMisalign = 0.0f;
    float coreFlux = 0.0f;
    float generation = 0.0f;
    // 0 = estable, 1 = a punto de reventar.
    float instability = 0.0f;

private:
    int LevelOf(Lever lever) const;
    void UpdateStatus();

    const ControlPanel* m_panel = nullptr;
    const CoolantGrid* m_routing = nullptr;
    ReactorStatus m_status = ReactorStatus::Standby;

    std::deque<HistorySample> m_history;
    float m_historyT = 0.0f;
    float m_time = 0.0f;
};

} // namespace anomaly

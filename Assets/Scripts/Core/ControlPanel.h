#pragma once

// El estado del panel de control: las tres fases de arranque y las cuatro
// palancas. Port de `Proyectos godot/AN0MALY/scripts/control_panel.gd`.
//
//   Fases de inicializacion (botones, en orden):
//     1  luces del fondo + salen los lasers + se carga la energia
//     2  escudo gravitatorio alrededor del punto de la singularidad
//     3  singularidad: aparece el agujero negro
//   Con las 3 fases hechas se destapan las 4 palancas (niveles 1..5).
//
// Flujo de un boton:
//   PressPhase(i) -> phaseStarted(i)   (quien hace los efectos los corre)
//   CompletePhase(i) -> phaseCompleted(i) -> coverOpening(i) -> [la vista
//   desliza la tapa] -> CoverOpened(i) -> phaseReady(i + 1). Tras la fase 3 la
//   tapa que se abre es la de las palancas -> leversUnlocked.
//
// DOS COSAS QUE EN GODOT ERAN `await` Y AQUI NO
//
// 1. La espera del placeholder. `press_phase` hacia
//    `await get_tree().create_timer(...)`; aqui es un contador que baja en
//    `Tick`. No es una traduccion peor: es lo que hace que el dominio no
//    necesite un planificador de corrutinas para avanzar, y por lo tanto que
//    se pueda probar con un bucle `for` que llama a Tick(1/60) mil veces.
// 2. La apertura de la tapa. `complete_phase` hacia `await cover.open()`, o
//    sea que el dominio esperaba a una animacion. Aqui el dominio AVISA
//    (`coverOpening`) y espera a que le contesten (`CoverOpened`). Si nadie
//    escucha `coverOpening` - una prueba del dominio a secas - sigue de largo,
//    igual que Godot seguia de largo con `cover == null`.

#include "Event.h"

#include <array>
#include <string_view>
#include <vector>

namespace anomaly {

// Las cuatro palancas. Un enum y no la StringName de Godot: en C++ una cadena
// mal escrita es un nivel que siempre vale 1 y ningun error en ninguna parte,
// mientras que un enum mal escrito no compila. Los nombres siguen existiendo
// (LeverName) porque la interfaz los muestra y porque el guardado los va a
// necesitar legibles.
enum class Lever { Lateral, Diagonal, Fans, Shield, Count };

inline constexpr int kLeverCount = static_cast<int>(Lever::Count);

const char* LeverName(Lever lever);
bool LeverFromName(std::string_view name, Lever& out);

// El estado de un boton de fase, tal cual lo pinta la interfaz.
enum class ButtonState { Locked, Ready, Running, Done };

const char* ButtonStateName(ButtonState state);

class ControlPanel {
public:
    ControlPanel() { Reset(); }

    // Vuelve al estado de recien encendido SIN tocar las conexiones. Hace
    // falta porque el estado de un `Scripts.dll` sobrevive a Detener/Play: sin
    // esto, la segunda corrida empezaria con las fases ya hechas.
    void Reset();

    // Una vez por frame. Solo hace falta para las fases sin secuencia propia.
    void Tick(float deltaSeconds);

    // --- Las fases --------------------------------------------------------

    // index va de 1 a kPhases.
    ButtonState StateOf(int index) const;

    // Inicia la fase si es la que toca. Devuelve si se acepto.
    bool PressPhase(int index);

    // La fase termino (lo llama quien corre sus efectos, o el placeholder).
    void CompletePhase(int index);

    // Una secuencia se hace cargo de la fase `index`: sin temporizador.
    void RegisterPhase(int index);

    // La vista termino de deslizar la tapa que `coverOpening` pidio.
    void CoverOpened(int index);

    int Phase() const { return m_phase; }
    int Running() const { return m_running; }
    int ReadyUpto() const { return m_readyUpto; }
    // True mientras se espera a que una tapa termine de abrirse.
    bool WaitingCover() const { return m_waitingCover != 0; }

    // --- Las palancas -----------------------------------------------------

    bool LeversLocked() const { return !m_unlocked; }
    int Level(Lever lever) const;
    void SetLevel(Lever lever, int level);

    // --- Senales ----------------------------------------------------------

    Event<int> phaseStarted;
    Event<int> phaseCompleted;
    Event<int> phaseReady;
    // La tapa a abrir despues de la fase `index`: para 1 y 2 es el cristal del
    // boton siguiente, para 3 es la tapa de las palancas.
    Event<int> coverOpening;
    Event<Lever, int> levelChanged;
    Event<> leversUnlocked;

private:
    void AdvanceAfterCover(int index);

    int m_phase = 0;        // fases completadas (0..3)
    int m_running = 0;      // fase en curso (0 = ninguna)
    int m_readyUpto = 1;    // ultimo boton destapado
    int m_waitingCover = 0; // fase cuya tapa se esta abriendo (0 = ninguna)
    bool m_unlocked = false;

    float m_placeholderLeft = 0.0f;
    std::vector<int> m_handled; // fases que completa su propia secuencia

    std::array<int, kLeverCount> m_levels{};  // Reset() los pone en kLevelMin
};

} // namespace anomaly

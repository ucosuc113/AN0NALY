#pragma once

// Los numeros del panel y del reactor, en un solo sitio.
//
// Regla 4 de docs/01-arquitectura.md: "los numeros son datos". No estan aqui
// por prolijidad: estan aqui para poder reajustar el balance sin tocar la
// logica, y sobre todo para que una prueba pueda leer el MISMO numero que usa
// el juego en vez de repetirlo a mano - una prueba que copia una constante
// deja de probar el dia que la constante cambia, y no falla al hacerlo.
//
// Salen tal cual de `Proyectos godot/AN0MALY/scripts/reactor_sim.gd` y
// `control_panel.gd`. Los valores son de ciencia ficcion: sirven para leer
// tendencias, no para hacer cuentas.
//
// Sin un solo include del motor, porque de aqui tira `Core/` (ver la regla 2).

namespace anomaly::tuning {

// --- El panel -------------------------------------------------------------

inline constexpr int kLevelMin = 1;
inline constexpr int kLevelMax = 5;
inline constexpr int kPhases = 3;

// Cuanto tarda una fase que todavia no tiene su secuencia propia. En Godot es
// `placeholder_duration`, y sigue siendo un placeholder aqui: las secuencias
// de verdad (phase_one.gd y sus hermanas) son R4.
inline constexpr float kPlaceholderPhaseSeconds = 2.0f;

// --- El reactor -----------------------------------------------------------

// Hasta donde puede bajar el nucleo (la misma cifra que canta el final de
// congelamiento).
inline constexpr float kCryoFloor = 0.3f;

// Umbrales de LECTURA para el estado del panel. Los que disparan los finales
// viven en el director de crisis (R6), no aqui.
inline constexpr float kHotTemp = 9000.0f;
inline constexpr float kColdTemp = 120.0f;

// Piso de temperatura en derretimiento: FLOOR + meltdown * SPAN. Con meltdown
// yendo de 0.25 a 1.0 por la pista, va de 16.5K a 39K.
inline constexpr float kMeltdownFloor = 9000.0f;
inline constexpr float kMeltdownSpan = 30000.0f;

// Cuanto enfria cada punto de caudal por debajo del ambiente. Subirlo hace
// mas facil llegar al congelamiento con los lasers encendidos.
inline constexpr float kCryoPower = 16.0f;

inline constexpr float kAmbientTemp = 22.0f;

// Lasers: potencia por nivel y cuanto se acerca al objetivo por segundo. Las
// dos velocidades son distintas a proposito: es lo que hace que se VEA el
// retraso entre mover la palanca y que el numero llegue.
inline constexpr float kLateralPerLevel = 180.0f;
inline constexpr float kDiagonalPerLevel = 140.0f;
inline constexpr float kLateralRate = 55.0f;
inline constexpr float kDiagonalRate = 45.0f;

// Ventiladores.
inline constexpr float kFanBaseRpm = 300.0f;
inline constexpr float kFanPerLevel = 450.0f;
inline constexpr float kFanRate = 400.0f;

inline constexpr float kInjectionPerPower = 0.013f;

// Refrigerante del escudo.
inline constexpr float kCoolantPerLevel = 18.0f;
inline constexpr float kCoolantBase = 10.0f;
inline constexpr float kCoolantRate = 12.0f;
inline constexpr float kRouteTau = 1.2f;

// Balance termico.
inline constexpr float kHeatPerLateral = 18.0f;
inline constexpr float kHeatPerDiagonal = 26.0f;
inline constexpr float kCoolingPerFanRpm = 1.0f / 900.0f;
inline constexpr float kCoolingPerCoolant = 0.025f;
inline constexpr float kMeltdownHeat = 26000.0f;
inline constexpr float kTempTau = 4.0f;
inline constexpr float kTempTauMeltdown = 6.0f;
inline constexpr float kStabilizeTemp = 2800.0f;

inline constexpr float kDefaultPurgeSeconds = 30.0f;

// La grafica del monitor izquierdo (R2). El historial se llena ya, porque es
// del dominio y no de la vista: R2 lo dibuja, no lo calcula.
inline constexpr int kHistorySize = 120;
inline constexpr float kHistoryStep = 0.25f;
inline constexpr float kHistoryLateralFull = 900.0f;
inline constexpr float kHistoryDiagonalFull = 700.0f;
inline constexpr float kHistoryTempFull = 20000.0f;
inline constexpr float kHistoryCoolantFull = 100.0f;

// --- La vista del panel ---------------------------------------------------
//
// Estos son de la presentacion y no del dominio, pero son numeros igual y
// tenerlos repartidos por tres scripts es como se llega a que la tapa de las
// palancas se deslice distinto que la de los botones sin que nadie lo haya
// decidido.

// Cuanto se hunde una bolita al apretarla, en metros.
inline constexpr float kButtonPressDepth = 0.005f;
inline constexpr float kButtonPressDown = 0.06f;
inline constexpr float kButtonPressHold = 0.08f;
inline constexpr float kButtonPressUp = 0.22f;

// La tapa: primero baja un poco (se "suelta") y despues se desliza hacia la
// pared. El desplazamiento es en X del mundo porque es hacia donde esta la
// pared en esta sala.
inline constexpr float kCoverDrop = 0.004f;
inline constexpr float kCoverSlideX = -0.17f;
inline constexpr float kCoverDuration = 0.9f;

// La palanca.
inline constexpr float kLeverOverdrag = 0.2f;
inline constexpr float kLeverFollowSpeed = 30.0f;
inline constexpr float kLeverSnapSeconds = 0.18f;
// Distancia entre muescas si la placa no dice cual es (ver LeverHandle).
inline constexpr float kLeverFallbackStep = 0.0167f;

// El resaltado al pasar el puntero NO esta aqui, y no es un olvido: en Godot
// son dos shaders (hover_edges / hover_outline) puestos como `next_pass` de
// una COPIA del material de esa instancia, y el motor no tiene todavia
// override de material por instancia. Hacerlo moviendo el transform tampoco
// sirve: el origen de estos nodos viene del FBX y esta lejos de la malla, asi
// que escalar un poco la pieza la MUEVE en vez de agrandarla.
// Mientras tanto el aviso de "esto se puede tocar" lo da el HUD, que dice que
// hay debajo del puntero. Queda anotado como hueco en docs/02.

} // namespace anomaly::tuning

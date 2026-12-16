#pragma once

// Los numeros de la crisis, en un solo sitio. Hermano de `PanelTuning.h`, que
// ya avisa que los umbrales que DISPARAN los finales no son suyos sino de aqui.
//
// Salen tal cual de los `@export` de
// `Proyectos godot/AN0MALY/scripts/crisis_director.gd`. La distincion que hace
// falta entender antes de tocar ninguno:
//
//   los umbrales de LECTURA (PanelTuning) deciden que CANTA el panel
//   los de aqui deciden que PASA
//
// `kHotTemp` de PanelTuning y `kOverheatTemp` de aqui valen los dos 9000, y esa
// coincidencia es de diseno - el panel se pone rojo justo cuando empieza a
// correr el reloj de la contencion - pero son dos decisiones distintas y
// separarlas es lo que deja mover una sin mover la otra.
//
// Sin un solo include del motor, porque de aqui tira `Core/`.

namespace anomaly::crisis {

// --- Congelamiento --------------------------------------------------------
//
// LO DECIDE LA TEMPERATURA, NO EN QUE NUMERO QUEDO CADA PALANCA. El
// refrigerante del escudo es criogenico, asi que con caudal alto y los lasers
// bajos el nucleo cae por debajo del ambiente. Hay MARGEN: no es una
// combinacion exacta, es toda la region de configuraciones que dejan el nucleo
// bastante frio, y se ve venir en el monitor.

// Primer aviso frio (azul, sin cuenta): el nucleo va camino al congelamiento.
inline constexpr float kChillTemp = 900.0f;

// Por debajo de esto el nucleo empieza a congelarse de verdad.
inline constexpr float kCryoTemp = 120.0f;

// Cuanto hay que sostenerlo ahi.
inline constexpr float kFreezeHold = 6.0f;

// Si se calienta antes de tiempo la cuenta RETROCEDE en vez de perderse, y al
// doble de velocidad. Que retroceda y no se borre es lo que hace que el jugador
// entienda que estuvo cerca; que retroceda rapido es lo que evita que se pueda
// llegar al final a base de entrar y salir del umbral.
inline constexpr float kFreezeLossRate = 2.0f;

// --- Sobrecalentamiento ---------------------------------------------------

// Primer aviso (ambar, sin cuenta atras): todavia no pasa nada, pero la sala ya
// se queja.
inline constexpr float kWarnTemp = 5500.0f;

// De aqui para arriba corre el reloj de la contencion.
inline constexpr float kOverheatTemp = 9000.0f;

// Cuanto aguanta la contencion con el nucleo pasado de vueltas.
inline constexpr float kMeltdownHold = 26.0f;

// Los ultimos segundos de esa espera: cuenta atras y bips que se aceleran.
inline constexpr float kFinalCount = 10.0f;

// Integridad del escudo por debajo de la cual se considera roto. Un escudo roto
// es una falla MAS GRAVE que el calor, asi que el reloj corre al doble.
inline constexpr float kBrokenShield = 45.0f;
inline constexpr float kBreachRate = 2.0f;

// Y si se enfria a tiempo, la contencion se recupera mas rapido de lo que
// cedio. Es deliberado: castigar el error con una recuperacion lenta convierte
// un susto en un rato de espera mirando una barra.
inline constexpr float kRecoverRate = 2.5f;

// --- La sala quejandose ---------------------------------------------------

// Crujidos sueltos mientras sube el calor, con su parpadeo y su sacudida.
inline constexpr float kCreakMin = 2.5f;
inline constexpr float kCreakMax = 6.0f;
inline constexpr float kStrainShake = 0.003f;
inline constexpr float kStrainShakeSeconds = 0.25f;
inline constexpr float kStrainFlicker = 0.35f;

// El sobrecalentamiento de los emisores acompana al aviso ambar, y llega hasta
// un tercio: teniirlos de rojo entero en el primer aviso deja sin lenguaje al
// derretimiento, que es cuando de verdad se sobrecargan.
inline constexpr float kWarnOverload = 0.35f;

// Los bips de la cuenta atras. No son la sirena (esa viene con el
// derretimiento y va mas baja).
inline constexpr float kTickSlow = 0.9f;
inline constexpr float kTickFast = 0.4f;
inline constexpr float kTickFastFrom = 5.0f;

// --- La sala de emergencia (R6-b) y lo que sigue ---------------------------

// Estabilizar un derretimiento frenado a tiempo. Todavia sin usar: es R6-d.
inline constexpr float kStabilizeTime = 30.0f;

// Purga criogenica: desde donde se puede apretar el boton azul, hasta donde el
// refrigerante alcanza, y cuanto tarda en llegar al fondo.
inline constexpr float kPurgeUnlockTemp = 4000.0f;
inline constexpr float kPurgeSafeTemp = 28000.0f;
inline constexpr float kPurgeSeconds = 30.0f;

// Apagado de emergencia: pasado esto, el intento de destruirlo lo ENCIENDE.
inline constexpr float kShutdownMaxTemp = 34000.0f;

} // namespace anomaly::crisis

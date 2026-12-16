#pragma once

// Los numeros del derretimiento, la purga, el apagado y los finales. Salen de
// `crisis_director.gd` (sus constantes y sus @export) tal cual.
//
// La pista del derretimiento ("Kinetic Energy") va a 90 BPM, compas de 2,667 s.
// Todos los tiempos de aqui son SEGUNDOS DE ESA PISTA: los tres actos, los
// golpes al pulso, el climax y el ultimo golpe caen donde caen en la cancion.

namespace anomaly::meltdown {

inline constexpr double kBeat = 60.0 / 90.0;
inline constexpr double kBar = kBeat * 4.0;

// El punto de no retorno, el climax y el ultimo golpe.
inline constexpr double kNoReturn = 175.0;
inline constexpr double kClimaxT = 178.5;
inline constexpr double kFinalHit = 199.5;
// Cuanto se adelanta un corte de camara a su golpe: lo que tarda en taparse.
inline constexpr double kCutLead = 0.23;
// CORE DETONATION: la pista "salta" aca. Los 8 s hasta el no retorno son el
// intento de apagado que sale mal.
inline constexpr double kDetStart = kNoReturn - 8.0;

// Los actos, y lo que empieza en cada momento.
inline constexpr double kActII = 58.0;
inline constexpr double kActIII = 128.0;
// Pasado esto ya no hay vuelta atras, se haga lo que se haga.
inline constexpr double kLockout = 155.0;
inline constexpr double kTearFrom = 34.0;  // el agujero empieza a arrancar piezas
inline constexpr double kWavesFrom = 52.0; // ondas expansivas
inline constexpr double kRouteFrom = 20.0; // se queman los reles del refrigerante

// El aborto mira lo que el reactor HACE, no las palancas (con su inercia).
inline constexpr float kAbortCoolant = 70.0f;
inline constexpr float kAbortFanRpm = 1900.0f;
inline constexpr float kAbortLaserPower = 700.0f;
inline constexpr int kAbortEmitters = 3;

// La pista va casi a tope: la sirena va por debajo, no al reves.
inline constexpr float kTrackDb = -1.0f;
// La sirena suena a rafagas, no sin parar: una alarma continua en estos 650 Hz
// se come la melodia y el oido deja de registrarla.
inline constexpr float kSirenDb = -23.0f;

// Cuantos de los primeros emisores son laterales (los que cortan en el apagado).
inline constexpr int kLateralCount = 3;

// Los colores del corte: los laterales dejan de contener y pasan a desintegrar.
inline constexpr float kShutdownDeep[3] = {0.35f, 0.08f, 0.0f};
inline constexpr float kShutdownMid[3] = {1.0f, 0.42f, 0.05f};
inline constexpr float kShutdownHot[3] = {1.0f, 0.92f, 0.65f};
inline constexpr float kShutdownLight[3] = {1.0f, 0.55f, 0.15f};

// Cuanto se inclina el disco en el climax (para verlo de frente), en grados.
inline constexpr float kDiscTilt[3] = {35.0f, 0.0f, 10.0f};

// Despues de estabilizar: un rato sin vigilar, y cuanto tarda en asentarse.
inline constexpr float kStabilizeCooldown = 12.0f;

} // namespace anomaly::meltdown

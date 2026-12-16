#pragma once

// Las reglas del derretimiento, sin motor. Es la mitad LOGICA de
// `crisis_director.gd` (la otra mitad, la coreografia, es
// `Direction/CrisisDirector.cpp`).
//
// Todo lo de aqui es una funcion del segundo de pista y de lo que hace el
// reactor: en que acto se esta, cada cuanto se arranca una pieza y con cuanta
// ventana para salvarla, cuando suena la sirena, que le falta al jugador para
// frenarlo, que cosas se traga el agujero y cuando. Ninguna lleva estado, y por
// eso un `for` sobre los 175 segundos las prueba enteras sin esperar ninguno.
//
// Lo que si lleva estado - en que fase esta la crisis, que final va a dar - es
// del director, porque es lo que se coreografia.

#include <string>
#include <vector>

namespace anomaly::meltdown {

int ActAt(double t);
const char* ActName(int act);

// Cada cuanto se arranca una pieza / se quema un rele. El violento (el que
// viene de una purga que no alcanzo) va al doble.
float TearEvery(double t, bool violent);
float BurnEvery(double t, bool violent);
// Cuanto tiempo tiene el jugador para reenganchar la pieza: se achica hasta el
// bloqueo.
float TearWindow(double t);
// Cada cuantos compases una onda expansiva.
int WaveEveryBars(double t);
// Cuanto alcanza la onda (0,35..1) segun lo avanzado del derretimiento.
float WaveStrength(double t);

// La sirena: entra fuerte, despues a rafagas de un compas cada vez mas
// seguidas, y se queda puesta en el ultimo tramo. Devuelve dB (-60 = callada).
float SirenLevel(double t);

// Lo que necesita el aborto.
struct AbortInputs {
    bool violent = false;
    bool purged = false;
    float coolant = 0.0f;
    float fanRpm = 0.0f;
    int operationalEmitters = 7;
    float latPower = 0.0f;
    float diaPower = 0.0f;
};

// Que le falta al jugador para frenarlo. Vacio = ya se puede. Cada acto pide
// mas que el anterior.
std::string AbortGate(double t, const AbortInputs& in);

// La pista del cartel: si hay un anclaje pidiendo ayuda fuera de cuadro, eso
// manda (el jugador no puede adivinar que le arrancan algo mientras mira un
// monitor); despues, el refrigerante cortado; despues, lo que falta.
std::string Hint(const std::string& missing, bool cinematic, int offscreenPrompts, bool routingActive, bool flow);

// "T-MM:SS".
std::string Clock(float eta);

// Lo que el agujero se traga por su cuenta, al final.
struct HungerEvent {
    enum class Kind { Lights, Wave, Blade, Laser, Prop, All };
    double t = 0.0;
    Kind kind = Kind::Wave;
    float value = 0.0f;           // luces: cuantas; onda: fuerza
    std::vector<int> order;       // emisores: en que orden probar
    const char* prop = "";        // pieza: "crystal" o "left_monitor"
};
const std::vector<HungerEvent>& PreDevour();
const std::vector<HungerEvent>& ClimaxHunger();

// Para saltar el reloj de la pista sin poder saltar la pista (ver
// Music::ShiftTrackClock): cuanto hay que sumar para que `now` se lea como
// `target`, redondeado a compases enteros para que el pulso no se descuadre.
double BarAlignedShift(double now, double target);

// El final que va a dar un derretimiento que llega al climax.
const char* MeltdownEnding(bool violent, bool detonation);

} // namespace anomaly::meltdown

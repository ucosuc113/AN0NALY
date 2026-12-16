#pragma once

// El agujero negro reacciona con el mundo durante el derretimiento: R6-c. Port
// de `Proyectos godot/AN0MALY/scripts/singularity_hunger.gd`.
//
//   Shockwave(fuerza)   onda expansiva desde el horizonte, en el plano del
//                       disco. Al pasar por cada cosa la golpea: emisores que
//                       chispean, aspas que se sacuden, luces que parpadean,
//                       monitores con interferencia, la camara tiembla.
//   TearPart(emisor)    NO se lo traga entero: le arranca UNA pieza, con una
//                       ventana para que el jugador la salve (ClampPrompts).
//   TearBlade(aspa)     lo mismo con un aspa de los ventiladores.
//   Devour*(cosa)       se traga un emisor, un aspa, una luz o una pieza de la
//                       sala: cruje, se arranca y cae en espiral al horizonte.
//   Disintegrate(...)   el horizonte revienta en fragmentos (el apagado).
//   RestoreAll()        el jugador estabilizo: todo vuelve a su sitio.
//
// LO QUE SE TRAGA ES UNA COPIA, y es la idea mas linda del original: la pieza
// de verdad solo se ESCONDE, y la que cae hacia el horizonte es un clon de sus
// mallas. Asi `RestoreAll` es volver a mostrar - no hay que reconstruir nada, ni
// recordar donde estaba cada cosa.
//
// QUIEN DECIDE QUE se arranca, cuando y con cuanta ventana es la crisis
// (Direction/CrisisDirector). Esto solo sabe HACERLO.
//
// Las copias, las ondas y los orbes son objetos creados en marcha, colgados del
// nodo raiz de la escena (`Install(owner)`), que no tiene transform: asi su
// transform local ES el del mundo. Se borran al terminar de caer y en
// `Reset` - un segundo Play dentro del mismo Editor no puede encontrar los de
// la partida anterior.

#include <DirectXMath.h>

#include <vector>

namespace strace {
struct GameObject;
}

namespace anomaly {

class Laser;

class Hunger {
public:
    static void Install(strace::GameObject* owner);
    // Borra todo lo creado y olvida lo tragado (sin restaurarlo: es para una
    // partida nueva, que ya empieza con todo en su sitio).
    static void Reset();

    static void Shockwave(float strength = 1.0f);

    // --- Quien sigue en pie ----------------------------------------------
    static bool IsDevoured(const strace::GameObject* node);
    // Ni tragado entero ni sin cuerpo.
    static bool Alive(const Laser* laser);
    // Disparando (sin ninguna pieza menos).
    static int OperationalLasers();
    // El siguiente vivo en el orden dado (indices de Lasers::All()).
    static Laser* NextLaser(const std::vector<int>& order);
    // Al que le toca perder una pieza. `spread` reparte el dano (empieza por
    // los mas enteros); si no, remata a los mas rotos.
    static Laser* NextTornLaser(bool spread);
    static strace::GameObject* NextBlade();
    // Todas las aspas que quedan (ni tragadas ni tironeadas).
    static std::vector<strace::GameObject*> RemainingBlades();
    // Luces del exterior sin tragar, la mas cercana al agujero primero.
    static std::vector<strace::GameObject*> NextLights(int count);

    // --- Desarmar, con ventana de rescate --------------------------------
    static void TearPart(Laser* laser, float window, float fallTime = 2.0f);
    static void TearBlade(strace::GameObject* blade, float window, float fallTime = 1.8f);

    // --- Tragar entero ---------------------------------------------------
    static void DevourLaser(Laser* laser, float fallTime = 2.2f);
    static void DevourBlade(strace::GameObject* blade, float fallTime = 1.8f);
    static void DevourLight(strace::GameObject* light, float fallTime = 1.6f);
    static void DevourProp(strace::GameObject* node, float fallTime, const char* ripSound);

    static void Disintegrate(float strength, const DirectX::XMFLOAT3& color);

    static void RestoreAll();

    // --- Para las pruebas ------------------------------------------------
    static int DevouredCount();
    static int FlyingCount();
    static int WavesAlive();
    static int PendingCount();

private:
    Hunger() = delete;
};

} // namespace anomaly

#pragma once

// La direccion de luces de la partida. Port PARCIAL de
// `Proyectos godot/AN0MALY/scripts/lighting_director.gd`.
//
// Existe porque las fases no iluminan la sala pieza por pieza: cada una pide un
// ESTADO de luz ("bajad todo para que resalte el escudo", "apagon"), y quien
// sabe que luces hay y en que orden se tocan es esto. En el original es un nodo
// con las luces de la sala, el exterior, los ventiladores y los siete emisores
// por `@export`; aqui las encuentra por donde estan, como `OutsidePower`.
//
// DE LAS SEIS FUNCIONES DEL ORIGINAL, R5 PORTA TRES
//
//   dim_for_shield(t)   fase 2: el exterior y los emisores bajan   <- R5-a
//   blackout()          fase 3: se apaga TODO en cascada           <- R5-b
//   room_on(f)          vuelve solo la sala, con tirones           <- R5-b
//   flicker(s)          el tiron de la sala quejandose             <- R6-a
//   alarm(on, period)   la sala latiendo en rojo                   <- R6 (falta)
//
// `alarm` sigue sin escribirse, y por el mismo motivo que `flicker` no se
// escribio antes: existe para acompanar al DERRETIMIENTO, y hasta que ese exista
// no hay nada contra lo que mirar si late bien. `flicker` si tiene contra que
// mirarse desde R6-a, porque la sala ya cruje mientras sube el calor.
//
// LO QUE NO SE PUEDE PORTAR, Y NO ES EL HUECO DE SIEMPRE
//
// `dim_for_shield` tambien baja la luz propia de los VENTILADORES
// (`fans.fade_self_light`), y eso es `fan_spinner.gd`, que no esta portado -
// trabajo de juego, no de motor.
//
// Y el AMBIENTE global (`ambient_light_energy`) no se puede tocar desde un
// script: vive en el `environment` de la escena y `SceneService` da las raices,
// no los ajustes de la escena. **Al apagon se le nota**: en Godot el ambiente
// baja a cero con las luces, y aqui la sala queda con el ambiente del motor
// puesto - o sea en penumbra plana en vez de a oscuras. Es el hueco de motor
// mas concreto que deja R5, y es chico: un `SceneService::Environment()`
// mutable, o un `Lighting` del motor.

#include "Engine/Gameplay/Coroutine.h"

namespace strace {
struct GameObject;
}

namespace anomaly {

class Lighting {
public:
    // Encuentra las luces de la sala y se guarda su intensidad de la escena, que
    // es el 100% contra el que se miden todas las demas. Lo llama la direccion
    // al empezar una partida.
    //
    // Hace falta de verdad y no solo por prolijidad: `RoomOn` devuelve las luces
    // a una FRACCION de lo que valian, asi que si el valor de referencia se
    // tomara al apagarlas - como hace el original - una partida que empezara con
    // la sala ya apagada las devolveria a cero para siempre.
    //
    // Tambien es el Reset de este servicio, y por eso no hay uno aparte: vuelve
    // a leer las luces de la escena y las deja a su valor entero, que es lo que
    // un segundo Play dentro del mismo Editor necesita. Sin eso, la partida
    // siguiente a un apagon empezaria a oscuras y sin ninguna pista de por que.
    static void Install(strace::GameObject* owner);

    // Fase 2: el exterior al 45% y los emisores al 55%, en `seconds`. Se espera
    // - o no: en la cinematica se lanza y sigue, porque el fundido dura 6 s y
    // la secuencia tiene cosas que hacer en el compas siguiente.
    static strace::Co DimForShield(float seconds = 4.0f);

    // Fase 3: el apagon. Los emisores quedan tenues, los tubos de la sala se
    // apagan UNO POR UNO con su tiron, y despues el exterior por filas. Se
    // espera: dura unos cuatro segundos y la cinematica cuenta con ellos.
    //
    // La sala queda apagada DESPUES, a proposito: es lo que deja ver el agujero
    // negro, que es la unica fuente de luz del resto de la partida.
    static strace::Co Blackout();

    // Solo la sala vuelve, a `factor` de su intensidad original y con un par de
    // tirones. El exterior NO vuelve: se quedo apagado en la fase 3 y asi sigue.
    static strace::Co RoomOn(float factor = 0.75f);

    // R6: el tiron de luz de la sala quejandose. Cinco escalones en 0,44 s -
    // sube, casi se apaga, vuelve a medias, cae, vuelve - y termina SIEMPRE
    // devolviendo cada luz a donde estaba, que es lo que deja llamarlo cien
    // veces durante un derretimiento sin que la sala se vaya apagando sola.
    //
    // `strength` solo estira el primer escalon (el destello): los cuatro
    // siguientes son la caida, y hacerla proporcional convertiria un tiron
    // suave en un parpadeo distinto en vez de en el mismo mas flojo.
    //
    // Se lanza y no se espera: quien lo pide esta en medio de otra cosa.
    static strace::Co Flicker(float strength = 1.0f);

    // --- Lo que se mide ---------------------------------------------------

    // La ALARMA del derretimiento: las luces de la sala se tinen de rojo y
    // laten con `period` (un pulso por tiempo de la pista). Apagarla las
    // devuelve a su color y al 75%, que es como queda la sala despues de
    // `RoomOn` - igual que el original.
    //
    // Mientras late, un `Flicker` no toca las intensidades (la alarma las
    // reescribe cada frame): multiplica el latido, que es lo que hace el
    // `_flicker` del original.
    static void Alarm(bool on, float period = 0.667f);
    static bool AlarmOn();

    // La sala entera a `factor` de su intensidad de escena, de golpe. Es el
    // `_set_lights` de `game_intro.gd`: la intro apaga todo mientras dura el
    // menu y despues sube y baja los tubos con tirones que no son los de
    // `RoomOn` (aqui el destello y los dos tinks estan escritos a mano).
    static void SetRoomFactor(float factor);

    // Para las pruebas: deja la sala con esta suma de intensidades,
    // repartida en proporcion a la escena.
    static void RestoreForTest(float total);

    static bool Dimmed();
    static bool BlackedOut();
    static int RoomLightCount();

    // La suma de las intensidades de las luces de la sala. Una sola cifra
    // alcanza: lo que se comprueba es que pasen de algo a cero y de vuelta, no
    // cual es cada una.
    static float RoomLightTotal();

    // Lo que valia esa suma en la escena, o sea el 100%.
    static float RoomLightFull();

private:
    Lighting() = delete;
};

} // namespace anomaly

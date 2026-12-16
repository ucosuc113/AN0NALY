#pragma once

// El encendido del exterior. Port PARCIAL de
// `Proyectos godot/AN0MALY/scripts/outside_power.gd`.
//
// Al empezar la partida el exterior esta apagado. `PowerOn` lo enciende de
// arriba hacia abajo: un frente baja por la pared y cada FILA de luces prende
// con los tirones de un tubo fluorescente al pasar el frente.
//
// QUE FALTA, Y ES LA CUARTA VEZ
//
// El original tambien barre las TIRAS luminosas de la pared con un shader
// (`strip_power.gdshader`, que recibe la altura del frente). Eso necesita un
// material de shader por instancia, que el motor no tiene - es el mismo hueco
// que deja blanca la carcasa de un monitor, que impide el resaltado al pasar el
// puntero y que dejo a los emisores sin su bola de plasma.
//
// Las luces REALES si se portan enteras, y son la mitad que se ve: son las que
// iluminan la pared, los emisores y el escudo.
//
// NO ES UN SCRIPT, y por eso no hay que atarlo a ningun nodo. Hay UN exterior,
// no uno por objeto, y todo lo que necesita son las luces de `OutsideLights` -
// que encuentra solo. Un script ahi arriba solo agregaria un sitio mas donde
// olvidarse de ponerlo.

#include "Engine/Gameplay/Coroutine.h"

namespace anomaly {

class OutsidePower {
public:
    // Busca las luces, se guarda su intensidad de destino y las apaga. Lo llama
    // la direccion al empezar; sin esto el exterior arranca encendido, que es
    // como si la fase 1 ya hubiera pasado.
    static void Install();

    // El barrido, de arriba abajo. Se espera.
    static strace::Co PowerOn();

    // Apagado por filas, de abajo hacia arriba. Lo pide la crisis (R6).
    static strace::Co ShutDown(float seconds = 3.0f);

    // Todas las filas a `level` veces su intensidad, sin apagarlas ni cambiar
    // el orden de nada. Es el `fade_level` del original, y lo pide la fase 2: el
    // exterior baja al 45% para que el escudo resalte.
    //
    // No es lo mismo que ShutDown con un factor. Un apagado es por FILAS y en
    // orden - es un suceso, el apagon - y esto es un solo movimiento sobre todo
    // el exterior a la vez, que es un cambio de iluminacion. Hacerlo con el
    // mismo camino daria una bajada que recorre la pared, que se lee como que
    // algo se esta apagando.
    static strace::Co FadeLevel(float level, float seconds);

    // El factor en el que quedo el exterior. 1 = como lo dejo PowerOn.
    // Las luces de EMERGENCIA del derretimiento: las filas vuelven en rojo, a
    // tirones y cada una a su tiempo. `false` las devuelve a su color.
    static void Emergency(bool on);

    static float Level();

    static int RowCount();
    static int LightCount();
    static bool On();

private:
    OutsidePower() = delete;
};

} // namespace anomaly

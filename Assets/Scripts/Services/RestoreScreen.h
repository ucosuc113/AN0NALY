#pragma once

// La pantalla de "restableciendo instalaciones" que sigue a cada final. Port de
// `Proyectos godot/AN0MALY/scripts/restore_screen.gd`.
//
// Negro, texto de terminal en ambar (el lenguaje del CRT) y una barra de
// progreso. En el original termina RECARGANDO LA ESCENA: la partida empieza de
// nuevo, directo, como recien apretado ENTER THE ANOMALY.
//
// ESA ULTIMA LINEA NO SE PUEDE PORTAR TODAVIA. Un script de este motor no puede
// pedir que se recargue la escena - era parte del paquete de motor E4, que no se
// aprobo. Rehacer la partida desde el juego (devolver cada pieza de la sala a
// donde estaba) seria reescribir la mitad de los OnStart y dejar escondida la
// diferencia con una recarga de verdad. Asi que la pantalla llega a
// "FACILITY READY." y se queda ahi, con el cursor latiendo, y lo dice en el log.
// `Finished()` es lo que el dia de E4 dispara la recarga.

#include "Engine/Gameplay/Coroutine.h"
#include "Engine/UI/UiDrawList.h"

#include <string>

namespace anomaly {

class RestoreScreen {
public:
    static strace::Co Play(std::string headline);
    static bool Visible();
    static bool Finished();
    static void Reset();
    static void Update(float deltaSeconds);
    static void Draw(strace::UiDrawList& ui, float width, float height);

private:
    RestoreScreen() = delete;
};

} // namespace anomaly

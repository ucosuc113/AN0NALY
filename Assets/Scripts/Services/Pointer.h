#pragma once

// Del cursor a la pieza de la sala: hover, clic, arrastre y rueda.
//
// Es la mitad de `pixel_display.gd` que no era dibujar. Alla el rayo lo tiraba
// el nodo que mostraba el viewport pixelado, porque era el unico que sabia la
// escala entre el pixel de la ventana y el pixel del juego. Aqui esa cuenta ya
// esta hecha: `InputActions::CursorX/Y` llegan en pixeles del area que tiene la
// entrada -el panel Juego en el Editor, la ventana en el Player- y
// `UiService::Width/Height` dicen cuanto mide esa area. Las dos salen del mismo
// sitio, asi que no se pueden desincronizar.
//
// UN SOLO RAYO POR FRAME, y lo tira este. La alternativa -que cada boton se
// pregunte si el cursor esta encima- son 7 rayos por frame contra 153 objetos,
// y ademas no sabria resolver quien gana cuando dos se solapan.

#include "GameWorld.h"

namespace strace {
struct GameObject;
}

namespace anomaly {

class Pointer {
public:
    // Una vez por frame, despues de que el dominio avance. `camera` es la
    // camara con la que se DIBUJO este frame: tiene que ser la misma, o el
    // rayo no sale del pixel donde esta el cursor.
    // `camera` mira a traves de un RECTANGULO de la pantalla, que por defecto
    // es la pantalla entera. La pantalla partida (Services/SplitView.h) usa el
    // resto: la franja de abajo es otra camara mirando por otro rectangulo, y
    // sin decirselo el rayo saldria del pixel equivocado.
    //
    // `height` en cero quiere decir "hasta abajo del todo", que es el caso
    // normal y evita que quien no sepa de franjas tenga que medir nada.
    static void Update(const strace::GameObject* camera, float originY = 0.0f,
                       float height = 0.0f);

    // Suelta el hover y cualquier arrastre en curso. Al cambiar de vista de
    // camara, sobre todo: si no, la palanca que se estaba arrastrando se queda
    // pegada al puntero desde otra habitacion.
    static void Clear();

    // La UI de encima se quedo con el cursor ESTE frame (un cerco de rescate,
    // un menu): el puntero no ilumina ni clica nada del mundo. Se consume en el
    // siguiente Update, asi que quien bloquea lo tiene que pedir cada frame -
    // un bloqueo que se olvidara de soltarse dejaria la sala sin clics.
    static void BlockThisFrame();

    static strace::GameObject* Hovered();
    static bool Dragging();

    // El ultimo rayo que se tiro, para quien lo necesite (el HUD lo muestra).
    static const strace::Ray& LastRay();
    static bool HadRay();

private:
    Pointer() = delete;
};

} // namespace anomaly

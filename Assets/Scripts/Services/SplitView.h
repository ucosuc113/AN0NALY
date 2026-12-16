#pragma once

// La pantalla partida de la vista del panel. Port de
// `Proyectos godot/AN0MALY/scripts/split_view.gd`.
//
// Arriba sigue la camara de la sala; abajo, en una franja del 35% del alto,
// una SEGUNDA camara del mismo mundo mirando la cubierta del panel desde
// arriba. Entre las dos, una linea que se abre desde el centro con una pestana
// que dice CONTROL PANEL, y la franja lleva esquinas de visor.
//
// POR QUE ESTO NO EXISTIA HASTA AHORA
//
// Son dos camaras del mismo mundo en el mismo frame, y el motor no tenia por
// donde. `Views::GoTo("Panel")` movia la camara de la sala AL panel y lo
// mostraba a pantalla completa: se veia el panel y se le podia hacer clic, que
// era lo que R1 necesitaba, pero se perdia la composicion entera - y la
// composicion es la mitad de lo que esta vista es. El jugador tiene que seguir
// viendo la sala mientras toca los controles.
//
// `Engine/Rendering/SceneViews.h` es lo que lo abrio: la escena dibujada en una
// textura que la UI pega donde quiera.
//
// LA FRANJA PASA POR EL POST-PROCESO, Y ESO NO ES CASUALIDAD
//
// Se dibuja como UI, o sea ANTES del pase de post-proceso (ver
// `Engine/Rendering/PostProcess.h`). Asi la franja recibe la misma
// cuantizacion y el mismo dither que el resto de la imagen. En el original
// pasa lo mismo y por el mismo motivo: vive dentro del PixelViewport. Una
// franja sin cuantizar sobre una sala cuantizada no se lee como dos camaras,
// se lee como que una de las dos esta mal.

#include "Engine/UI/UiDrawList.h"

namespace strace {
struct GameObject;
}

namespace anomaly {

class SplitView {
public:
    // Busca el marcador de la camara de la franja y crea su vista. Lo llama la
    // direccion al empezar una partida.
    static void Install(strace::GameObject* owner);
    static bool Ready();

    // Abrir y cerrar. `Open` la muestra ya; la linea se abre sola despues (en
    // el original la apertura ocurre con la pantalla tapada por la transicion
    // de vistas, que es R7 - mientras tanto se ve abrirse, que no es peor).
    static void Open();
    static void Close();
    static bool IsOpen();

    // Una vez por frame, desde el HUD y DESPUES de todo lo demas que el juego
    // dibuje: la franja tapa lo que haya debajo, y el HUD de la sala no tiene
    // por que saber que existe.
    static void Draw(strace::UiDrawList& ui, float deltaSeconds);

    // --- Lo que el puntero necesita ---------------------------------------
    //
    // Es el `camera_at` del original: de un pixel de la pantalla, a que camara
    // le corresponde. Sin esto, un clic en la franja tiraria el rayo desde la
    // camara de la sala y agarraria lo que hubiera detras de la franja - que
    // es una forma muy fea de fallar, porque a veces acierta.

    // True si ese pixel cae dentro de la franja.
    static bool CursorInPane(float y);

    // La camara de la franja, y su rectangulo en la pantalla.
    static const strace::GameObject* PaneCamera();
    static float PaneTop();
    // Cuanto le falta a la franja para llegar a su sitio, en pixeles.
    static float SlideOffset();
    static float PaneHeight();

private:
    SplitView() = delete;
};

} // namespace anomaly

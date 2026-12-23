#pragma once

// Las franjas de cine de las secuencias, vistas desde quien las usa.
//
// La implementacion esta en `View/CinematicBars.cpp`; esto es solo la puerta,
// porque quien las abre es una secuencia de `Direction/` y no tendria que
// incluir un archivo de la vista para hacerlo.
//
// Son una fachada con estado por proceso, como `Views` y por la misma razon:
// hay UNAS franjas, no unas por script, y una corrutina que corre dentro de una
// secuencia no tiene forma de recibir un puntero a ellas.
//
// QUIEN LAS DIBUJA: `Draw` la llama el HUD una vez por frame. No se dibujan
// solas porque la lista de UI se vacia cada frame y el orden importa - las
// franjas van ENCIMA de todo lo demas, que es lo que las hace franjas.

#include "Engine/Gameplay/Coroutine.h"
#include "Engine/UI/UiDrawList.h"

#include <string>

namespace anomaly {

class CinematicBars {
public:
    // Abre las franjas y, si viene un subtitulo, lo escribe. Se espera.
    static strace::Co Show(std::string caption = "");
    static strace::Co Hide();

    // Escribe un subtitulo letra por letra, reemplazando el anterior. La
    // version que se espera y la que se lanza y sigue.
    static strace::Co Type(std::string text, strace::UiColor color);
    static void SetCaption(const std::string& text, const strace::UiColor& color);

    static strace::UiColor OkColor();
    static strace::UiColor TextColor();
    static bool Visible();
    static void Follow(int phase, float progress);

    // Una vez por frame, al final del dibujado de la UI.
    static void Draw(float deltaTime);

    // Al empezar a jugar: el estado sobrevive a Detener y volver a Play.
    static void Reset();

private:
    CinematicBars() = delete;
};

} // namespace anomaly

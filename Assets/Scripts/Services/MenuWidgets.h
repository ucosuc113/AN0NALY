#pragma once

// Los pedazos de interfaz que comparten el menu principal y la pausa: el boton
// de texto flotante, la pagina de AJUSTES y la de FINALES. R7, paquetes 1-3.
//
// Es de modo inmediato, como todo lo que dibuja `UiDrawList`: cada frame se
// llama a `Button(...)` y devuelve si se hizo clic. El estado que hace falta
// entre frames (el hover que se suaviza, el destello al pulsar) vive aqui,
// por id de boton.
//
// POR QUE ESTO NO ESTA EN EL CRT
//
// En el original, SETTINGS y ENDINGS son paginas de la TERMINAL del CRT, que se
// ve desde la sala y gira la mirada. Esa terminal esta oculta en la escena
// (ver CLAUDE.md) y su "levantar la mirada" es animacion. Lo que importa para
// que el juego sea FUNCIONAL es que los ajustes se puedan cambiar y los finales
// se puedan ver, y eso es lo mismo con cualquier lienzo: aqui son paginas del
// propio menu, con los mismos datos (`Settings`, `Endings`) que leeria el CRT.

#include "Engine/UI/UiDrawList.h"

#include <string>

namespace anomaly {

class MenuWidgets {
public:
    // Una vez por frame, antes de dibujar nada. `dt` en segundos REALES: la
    // pausa congela el juego y estos botones tienen que seguir animandose.
    static void BeginFrame(float dt);

    // Un boton de texto centrado en `cx`, con su borde superior en `y`.
    // `alpha` es cuanto se ve (el menu aparece y desaparece); solo responde si
    // `interactive` y se ve del todo. Devuelve true el frame en que se hace clic.
    static bool Button(strace::UiDrawList& ui, const std::string& id, const std::string& text, int cx,
                       int y, float alpha, bool interactive, bool primary = false);

    // Un titulo de pagina centrado.
    static void Title(strace::UiDrawList& ui, const std::string& text, int cx, int y, float alpha);

    // La pagina de ajustes entera (titulo, once filas y BACK). Devuelve true el
    // frame en que se pulsa BACK. Cada fila escribe en `Settings` al momento.
    static bool SettingsPage(strace::UiDrawList& ui, int width, int height, float alpha, bool interactive);

    // La pagina de finales (los seis, con su pista si siguen bloqueados y
    // BACK). Devuelve true el frame en que se pulsa BACK.
    static bool EndingsPage(strace::UiDrawList& ui, int width, int height, float alpha, bool interactive);

    // El cursor se movio / hubo clic este frame (para quien necesite saber si
    // el menu se quedo con la entrada).
    static bool Clicked();
    static float CursorX();
    static float CursorY();

private:
    MenuWidgets() = delete;
};

} // namespace anomaly

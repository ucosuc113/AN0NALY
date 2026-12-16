#pragma once

// EL RECTANGULO DEL JUEGO QUE DE VERDAD SE VE.
//
// El SubViewport escala por un entero REDONDEADO: con 426x240 en una pantalla de
// 1920x1080 la escala sale 4,5 -> 5 y la imagen mide 2130x1200. Se recortan 12
// filas arriba y abajo y 21 columnas por lado. El mundo lo aguanta (es encuadre),
// pero todo lo que se anclaba a `0` o a `Width()/Height()` desaparecia: las
// franjas de cine enteras con su texto, las flechas de los monitores, BACK.
//
// La cuenta la hace el host (`UiService::VisibleRect`), asi que aqui no hay ni
// una resolucion escrita: sin recorte esto es la imagen entera. Todo lo que se
// pegue a un borde se mide desde aqui; lo que CUBRE la pantalla (negro,
// destellos) sigue usando `Width()/Height()`.

#include "Engine/UI/UiService.h"

namespace anomaly {

struct SafeArea {
    float left, top, right, bottom;

    static SafeArea Get() {
        const strace::UiRect r = strace::UiService::VisibleRect();
        const float w = strace::UiService::Width(), h = strace::UiService::Height();
        // Un host que no lo ponga (o un rectangulo vacio) es la imagen entera.
        if (r.width <= 0.0f || r.height <= 0.0f) return {0.0f, 0.0f, w, h};
        return {r.x, r.y, r.x + r.width, r.y + r.height};
    }
};

} // namespace anomaly

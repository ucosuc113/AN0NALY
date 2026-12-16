#pragma once

// Los simbolos de las palancas y los colores del panel. Port de
// `Proyectos godot/AN0MALY/scripts/panel_icons.gd`.
//
// Son los MISMOS dibujos que llevan las placas en 3D, redibujados nitidos en
// la UI: en la franja del panel las texturas quedan mas chicas que su tamano
// nativo y no se leen. Por eso existe el HUD, y por eso los simbolos tienen que
// estar tambien aqui.
//
// COMO ARTE ASCII, igual que los glifos de `Engine/src/UI/PixelFont.cpp` y por
// la misma razon: para corregir uno se edita el dibujo y no hay ningun paso de
// generacion que se pueda olvidar. Cada linea es una fila de pixeles y las
// corridas de '#' se dibujan como un solo rectangulo.

#include "../Core/ControlPanel.h" // Lever

#include "Engine/UI/UiDrawList.h"

namespace anomaly::icons {

inline constexpr int kIconWidth = 15;
inline constexpr int kIconHeight = 9;

// El candado es 5x7 porque es un GLIFO de la fuente, no un simbolo de placa:
// en Godot vive en `pixel_font.gd` junto a la "A". Aqui esta en este archivo
// porque el `PixelFont` del motor tiene los 95 caracteres ASCII y ninguno de
// los extra que AN0MALY agrego (el candado, el aviso, las flechas, el grado y
// el "0" del titulo). Agregarlos al motor es un cambio de motor y va aparte;
// mientras tanto, el unico que el panel necesita se dibuja aqui.
inline constexpr int kPadlockWidth = 5;
inline constexpr int kPadlockHeight = 7;

// Que simbolo lleva cada palanca. En Godot salia del nombre de la textura de
// la placa; al pasar a `.strmesh` lo que sobrevive es el nombre del material,
// que en estas placas no dice nada (ver MeshPoints.h), asi que la
// correspondencia se declara.
enum class PanelIcon { LateralEnergia, DiagonalesEnergia, VentiladoresRefri, LasersRefri };

PanelIcon IconFor(Lever lever);

// Energia en naranja, refrigeracion en cian.
strace::UiColor IconColor(PanelIcon icon);

// Los cinco colores de los niveles, los mismos de las texturas de las placas.
// `level` va de 1 a 5; fuera de rango devuelve el mas cercano.
strace::UiColor LevelColor(int level);

// La esquina superior izquierda va en (x, y).
void DrawIcon(strace::UiDrawList& ui, PanelIcon icon, float x, float y, const strace::UiColor& color);
void DrawPadlock(strace::UiDrawList& ui, float x, float y, const strace::UiColor& color);

} // namespace anomaly::icons

#pragma once

#include "Engine/Scene/GameObject.h"

// Lo ultimo de la interfaz del original: el contorno de "esto se puede usar"
// (mesh_interactable.gd) y la barra BACK (view_back_button.gd).

namespace anomaly {

// Las esquinas naranjas que laten alrededor de lo que esta bajo el raton.
void DrawHoverOutline(strace::GameObject& owner, float deltaSeconds);

// Las flechas de los lados para pasar de un monitor a otro (monitor_nav.gd),
// tambien con A/D y las flechas del teclado.
void DrawMonitorNav(float deltaSeconds);

// La barra para salir de una vista, con su tecla SPACE. Arriba cuando la
// franja del panel ocupa la parte de abajo.
void DrawBackBar(float deltaSeconds);

} // namespace anomaly

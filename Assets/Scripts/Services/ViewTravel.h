#pragma once

#include <string>

// El cambio de vista CON su transicion (view_transition.gd): la pantalla se
// cubre de cuadros que giran, la camara salta detras y se destapa. Solo para
// lo que hace el jugador; las cinematicas van a compas y usan Views::GoTo.
namespace anomaly::view_travel {

void Go(const std::string& view);
void Back();
bool Busy();

// Avanza y dibuja. Va el ultimo de la interfaz.
void Draw(float deltaSeconds);

} // namespace anomaly::view_travel

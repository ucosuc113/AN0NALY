#pragma once

#include "Engine/Scene/GameObject.h"

// La caja fantasma del marco: un cubo estirado a la medida y el giro de lo
// senalado, que solo pinta sus aristas (Assets/Shaders/HoverFrame.hlsl). Es el
// modelo simplificado del marco: nada se calcula contra la malla real.
namespace anomaly::ghost_frame {

// Con este nombre el picking la ignora: es un dibujo, no un objeto.
inline constexpr const char* kName = "HoverGhost";

// Ajusta la caja (colgada de `owner`, se crea la primera vez) a `target`.
// Con `target` nulo o intensidad 0 la apaga.
void Show(strace::GameObject& owner, const strace::GameObject* target, float intensity);

} // namespace anomaly::ghost_frame

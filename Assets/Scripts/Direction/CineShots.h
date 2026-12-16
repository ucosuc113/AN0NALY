#pragma once

// Los tres planos de camara alrededor del escudo, que las fases 2 y 3
// comparten.
//
// En el original los registra `phase_two.gd` en su `_register_shots` y la fase
// 3 los usa por su nombre, dando por hecho que la 2 ya corrio. Aqui eso seria
// un acoplamiento invisible: si algun dia se puede empezar una partida en la
// fase 3 -una prueba, un atajo de desarrollo, el menu de finales de R7- los
// cortes de esa cinematica caerian en vistas que no existen y se irian a la
// sala sin que nadie se entere de por que.
//
// Asi que los registra QUIEN LOS USA, y registrarlos dos veces vale: es el
// mismo calculo sobre la misma posicion del escudo, asi que la segunda vez
// escribe los mismos numeros.
//
// POR QUE SE CALCULAN Y NO SE HORNEAN COMO MARCADORES DE ESCENA
//
// Porque estan definidos RELATIVOS al escudo ("un metro a la derecha,
// mirandolo"). Copiarlos a la escena como tres marcadores con sus angulos
// seria escribir a mano unos numeros que dejan de ser correctos el dia que
// alguien mueva el escudo cinco centimetros - y el sintoma seria un plano que
// ya no encuadra lo que existe para encuadrar. `Views::GoTo` mira primero los
// marcadores de la escena y despues estos, asi que si alguien QUIERE fijar uno
// a mano, lo hace poniendo un nodo con ese nombre y sin tocar codigo.

#include "../Services/Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"

namespace anomaly {

constexpr const char* kCineCenter = "CineCenter";
constexpr const char* kCineWide = "CineWide";
constexpr const char* kCineLow = "CineLow";

// Los mismos desplazamientos del original, CON LA Z ESPEJADA - que es lo que el
// convertidor le hizo a la escena entera, porque Godot es diestro y este motor
// es zurdo. Sin espejar, los tres planos quedarian del lado de adentro del
// ventanal mirando a la pared.
inline void RegisterShieldShots() {
    const strace::GameObject* shield =
        strace::FindByPath(strace::SceneService::Roots(), "Outside/GravityShield");
    if (!shield) {
        strace::Log::Warn(L"[r5] sin escudo en la escena: las cinematicas usan las vistas de siempre");
        return;
    }
    // Con la escala de `Outside`: sin ella los planos miraban 2 m por delante
    // del escudo y lo dejaban cortado en una esquina.
    const DirectX::XMFLOAT3 c = strace::ComputeWorldPoint(*shield);
    // Las distancias son las del original, donde `Outside` no esta escalado.
    // Aqui si, y el escudo crece con el: sin escalarlas tambien, la camara
    // queda dentro de su encuadre y la reticula se sale por arriba y abajo.
    DirectX::XMFLOAT4X4 world;
    DirectX::XMStoreFloat4x4(&world, strace::ComputeWorldMatrix(*shield));
    const float k = DirectX::XMVectorGetX(
        DirectX::XMVector3Length(DirectX::XMVectorSet(world._11, world._12, world._13, 0.0f)));
    const auto at = [&c, k](float x, float y, float z) {
        return DirectX::XMFLOAT3{c.x + x * k, c.y + y * k, c.z + z * k};
    };
    Views::Register(kCineCenter, at(0.85f, 0.4f, -1.0f), c);
    Views::Register(kCineWide, at(-1.4f, 1.25f, -1.05f), c);
    Views::Register(kCineLow, at(0.5f, -0.75f, -1.1f), c);
}

} // namespace anomaly

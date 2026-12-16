#pragma once

// Los anclajes de emergencia. Port de
// `Proyectos godot/AN0MALY/scripts/clamp_prompts.gd`.
//
// Durante el derretimiento el agujero negro tira de una pieza (un cabezal, un
// anillo, un aspa) antes de arrancarla. Mientras la sacude aparece un cerco
// sobre ella EN LA VISTA, no en un menu: el jugador tiene unos segundos para
// clicarlo y volver a trabar los clamps.
//
//   const int id = ClampPrompts::Open(pieza, 2.6f, color);
//   co_await WaitUntil([id] { return ClampPrompts::Resolved(id); });
//   const bool salvada = ClampPrompts::Saved(id);
//
// El cerco se va cerrando mientras queda tiempo (los clamps bajando) y late mas
// rapido cuanto menos queda. Si la pieza no se ve (la camara mira otra cosa, o
// quedo detras), no se dibuja ni se puede clicar, pero el aviso sigue vivo:
// `OffscreenCount` es lo que la crisis usa para decirle al jugador que mire por
// el ventanal.
//
// EL CLIC ES DE LA UI ANTES QUE DEL MUNDO. En Godot el cerco es un Control y se
// come el evento antes de que llegue al picking. Aqui el puntero (que tira el
// rayo al mundo) y los cercos leen el mismo boton, asi que `Update` corre ANTES
// que `Pointer::Update` y, si el cursor esta sobre un cerco, se lo dice
// (`Pointer::BlockThisFrame`): un clic en un cerco no puede ademas apretar lo
// que haya detras.

#include <DirectXMath.h>

namespace strace {
struct GameObject;
class UiDrawList;
}

namespace anomaly {

class ClampPrompts {
public:
    static int Open(const strace::GameObject* target, float window, const DirectX::XMFLOAT3& tint);

    static bool Resolved(int id);
    static bool Saved(int id);

    static int OffscreenCount();
    static int LiveCount();

    // Cierra todos sin salvar nada (al estabilizar o al entrar al climax).
    static void Clear();

    // La logica y el clic: antes del puntero.
    static void Update(float deltaSeconds);
    // El dibujo: desde la capa de arriba de la UI.
    static void Draw(strace::UiDrawList& ui);

    // Con REDUCE FLASHING el latido apenas se nota.
    static void SetCalm(bool calm);

    // Para las pruebas: resolver un aviso como si el jugador lo hubiera clicado.
    static void ResolveForTest(int id, bool saved);
    // El ultimo que se abrio (0 = ninguno todavia).
    static int LastOpened();

    // Partida nueva: se vuelve a ensenar el cartel CLAMP en los primeros.
    static void Reset();

private:
    ClampPrompts() = delete;
};

} // namespace anomaly

#pragma once

// El aviso de final desbloqueado, arriba a la derecha (ending_toast.gd): entra
// deslizandose, escribe el nombre, espera y sale. Varios seguidos hacen cola.
// Lo dibuja `View/OverlayLayer`, encima de todo.

#include "Engine/UI/UiDrawList.h"

#include <string>

namespace anomaly {

class EndingToast {
public:
    // Pone un final en la cola (solo los NUEVOS: lo decide quien llama).
    static void Push(const std::string& endingId);
    static void Reset();
    // Avanza el reloj y dibuja. `dt` en segundos.
    static void Draw(strace::UiDrawList& ui, float width, float dt);

private:
    EndingToast() = delete;
};

} // namespace anomaly

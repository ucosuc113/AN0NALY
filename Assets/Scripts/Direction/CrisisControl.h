#pragma once

// Pedidos a la direccion de la crisis desde FUERA de ella: la consola de
// desarrollo (View/DevShortcuts) y las pruebas.
//
// El director es un script y su estado es suyo; nadie mas puede llamarle a
// `_start_meltdown()` como hacia `dev_shortcuts.gd` con un nodo de Godot. Asi
// que se le DEJA un pedido y el lo atiende en su proximo frame, cuando le toca
// y si le toca (un derretimiento pedido con otro en curso se ignora, igual que
// en el original).

#include <string>

namespace anomaly {

enum class CrisisCommand { None, Meltdown, Freeze, Shutdown, Detonation, Purge };

class CrisisControl {
public:
    static void Request(CrisisCommand command) { Pending() = command; }
    static CrisisCommand Take() {
        const CrisisCommand c = Pending();
        Pending() = CrisisCommand::None;
        return c;
    }

    // En que estado esta la crisis, para quien pregunta desde fuera ("idle",
    // "meltdown", "climax"...). Lo escribe el director cada frame.
    static std::string& StateName() {
        static std::string name = "idle";
        return name;
    }

private:
    static CrisisCommand& Pending() {
        static CrisisCommand c = CrisisCommand::None;
        return c;
    }
};

} // namespace anomaly

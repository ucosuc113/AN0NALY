#pragma once

// Los seis finales y cuales ya se vieron. Port de
// `Proyectos godot/AN0MALY/scripts/endings.gd`.
//
// Es dominio y no servicio: que finales existen, en que orden se listan, que
// pista se le da al jugador mientras uno sigue bloqueado y cuando un final es
// NUEVO son reglas del juego. Lo que no es de aqui es DONDE se guarda - eso es
// `Services/SaveData`, que es lo unico que toca el disco. Esta clase sabe
// escribirse y leerse a texto y nada mas, asi se prueba con un `for`.
//
// El formato es el de un `.cfg` de Godot reducido a lo que hace falta
// (`id=1` por linea): legible a mano, y un archivo de ajustes de una partida
// vieja que traiga claves de mas o de menos se lee igual.

#include "Event.h"

#include <array>
#include <string>
#include <string_view>

namespace anomaly {

struct EndingInfo {
    const char* id;
    const char* title;
    const char* hint; // lo que el CRT muestra mientras sigue bloqueado
};

class Endings {
public:
    static constexpr int kCount = 6;
    // En el orden de la lista del CRT, el del original.
    static const std::array<EndingInfo, kCount>& All();
    static const EndingInfo* Find(std::string_view id);

    bool IsUnlocked(std::string_view id) const;
    int Count() const;

    // True si es NUEVO (y entonces avisa por `unlocked`). Un id que no existe
    // no se desbloquea: un final mal escrito en la direccion no puede inventar
    // una septima linea en la lista.
    bool Unlock(std::string_view id);
    void Reset();

    std::string Serialize() const;
    void Deserialize(const std::string& text);

    Event<std::string> unlocked;

private:
    std::array<bool, kCount> m_unlocked{};
};

} // namespace anomaly

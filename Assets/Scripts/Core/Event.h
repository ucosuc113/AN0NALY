#pragma once

// Una senal minima, sin el motor.
//
// POR QUE NO `Engine/Gameplay/Signal.h`
//
// El motor ya tiene senales, son de cabecera y funcionan. Esta existe igual
// por la regla 2 de docs/01-arquitectura.md: **el dominio no incluye el
// motor**. `Core/` es la simulacion del reactor, y la simulacion tiene que
// poder compilarse y probarse sin D3D11, sin ventana y sin `Scripts.dll` - que
// es exactamente lo que va a necesitar el `Tests/` que el plan pide y que
// todavia no tiene como construirse.
//
// La diferencia de tamano entre las dos es el precio, y es chico: lo que
// `Signal` agrega sobre esto son las conexiones con vida propia
// (`ScopedConnection`) y el `co_await` sobre una senal. Las dos cosas son de
// la capa que dirige, no de la que simula: el dominio emite, no espera.
//
// Cuando el juego SI quiera esperar una senal del dominio desde una corrutina,
// lo que hace la capa 2 es conectar un `Event` a un `Signal` del motor. Eso es
// una linea, y deja la frontera donde tiene que estar.

#include <functional>
#include <utility>
#include <vector>

namespace anomaly {

template <typename... Args>
class Event {
public:
    using Handler = std::function<void(Args...)>;

    void Connect(Handler handler) {
        if (handler) m_handlers.push_back(std::move(handler));
    }

    void Emit(Args... args) const {
        // Sobre una COPIA: un manejador que conecta o desconecta otro dentro
        // de la emision invalidaria el vector en medio del recorrido. Pasa de
        // verdad - el panel conecta la apertura de una tapa desde dentro de
        // "fase completada" - y el sintoma seria un fallo de acceso que
        // aparece una vez cada tanto y nunca en una prueba.
        const std::vector<Handler> copy = m_handlers;
        for (const Handler& handler : copy) handler(args...);
    }

    void Clear() { m_handlers.clear(); }

    bool Empty() const { return m_handlers.empty(); }

private:
    std::vector<Handler> m_handlers;
};

} // namespace anomaly

#pragma once

// La consola de la sala de apagado de emergencia: QUE se puede tocar y CUANDO.
//
// Es la mitad de dominio de `Proyectos godot/AN0MALY/scripts/emergency_room.gd`
// (sus `can_*`, la secuencia y las luces de estado) mas las dos decisiones que el
// original le deja a `crisis_director.gd` al apretar: si la purga ALCANZA, y si el
// apagado forzado llega a tiempo. La otra mitad - la puerta que sube, los switches
// que giran, la escotilla, las vistas - es de la sala (`View/EmergencyRoom.cpp`),
// que mira este estado cada frame y lo anima.
//
//   la sala                       la consola, de izquierda a derecha
//   ---------                     -----------------------------------
//   cerrada hasta que el          tres ranuras de llave   la primera traba; las
//   desastre lo pide                                      tres van juntas
//   (`EmergencyAvailable`)        dos switches            en orden: el IZQUIERDO es
//                                                         el de seguridad y no hace
//                                                         nada salvo habilitar al
//                                                         derecho, que es el apagado
//                                                         forzado de verdad
//                                 boton criogenico        bajo una escotilla de
//                                                         cristal que hay que
//                                                         levantar
//
// POR QUE ESTO ES DOMINIO Y NO UN DETALLE DE LA SALA
//
// Porque las dos decisiones que salen de aqui son FINALES del juego, y se
// deciden por TEMPERATURA en el instante de apretar:
//
//   purga       por debajo de kPurgeSafeTemp el refrigerante alcanza y el nucleo
//               se va al fondo (congelamiento); por encima no alcanza y lo parte
//               (derretimiento violento)
//   apagado     por debajo de kShutdownMaxTemp desarma la singularidad; por
//               encima, el intento de destruirla la ENCIENDE (detonacion)
//
// Probar eso jugando es abrir la sala, meter las llaves, girar dos switches y
// acertar una temperatura que solo se mueve con inercia. Con esto sin motor son
// dos lineas por caso, a cualquier temperatura.
//
// Y la secuencia tiene reglas que se rompen en silencio si nadie las mira: un
// switch derecho que se deja girar primero es un apagado sin seguro, y eso se
// ve igual que uno con seguro hasta que alguien lo prueba en el orden malo.

namespace anomaly {

// Lo que la consola necesita saber del mundo, entero en cada llamada: asi una
// prueba puede inventar cualquier combinacion sin construir un reactor.
struct EmergencyInputs {
    // Hay un desastre encima (`CrisisWatch::EmergencyAvailable`).
    bool emergencyAvailable = false;
    float temp = 22.0f;
    // El reactor ya se purgo (por esta consola o por quien sea): no quedan
    // reservas que vaciar.
    bool reactorPurged = false;
};

// Las luces de estado del panel: rojo = todavia no, azul = se puede, verde =
// hecho. Son la UNICA guia que el jugador tiene de en que orden van las cosas.
enum class Lamp { Blocked, Ready, Active };

// Como termino lo que el jugador acaba de hacer.
enum class PurgeResult { None, Holds, Fails };
enum class ShutdownResult { None, Disarm, Detonation };

class EmergencyConsole {
public:
    static constexpr int kSwitches = 2;

    void Reset();

    // --- La puerta ---------------------------------------------------------
    bool CanOpen(const EmergencyInputs& in) const { return !m_open && in.emergencyAvailable; }
    bool Open(const EmergencyInputs& in);
    bool IsOpen() const { return m_open; }

    // --- Llaves y switches -------------------------------------------------
    bool CanInsertKeys() const { return m_open && !m_keysIn; }
    bool InsertKeys();
    bool KeysIn() const { return m_keysIn; }

    // El switch `index` se puede girar: llaves puestas y le toca a el.
    bool CanFlip(int index) const;
    // Lo gira. Con el segundo, el apagado queda armado y su resultado decidido
    // con la temperatura de ESTE momento.
    bool Flip(int index, const EmergencyInputs& in);
    int SwitchesOn() const { return m_switchesOn; }
    ShutdownResult Shutdown() const { return m_shutdown; }

    // --- Escotilla y boton criogenico --------------------------------------
    bool CanLiftCover() const { return m_open && !m_coverLifted; }
    bool LiftCover();
    bool CoverLifted() const { return m_coverLifted; }

    // El boton azul: escotilla abierta, el nucleo pasado del umbral y las
    // reservas todavia ahi.
    static bool PurgeReady(const EmergencyInputs& in);
    bool CanPurge(const EmergencyInputs& in) const;
    // Vacia las reservas. La suerte se decide AHORA, con la temperatura del
    // momento; despues no hay vuelta.
    PurgeResult Purge(const EmergencyInputs& in);
    PurgeResult Purged() const { return m_purge; }

    // --- Las cinco luces ----------------------------------------------------
    Lamp KeyLamp() const;
    Lamp SwitchLamp(int index) const;

private:
    bool m_open = false;
    bool m_keysIn = false;
    int m_switchesOn = 0;
    bool m_coverLifted = false;
    PurgeResult m_purge = PurgeResult::None;
    ShutdownResult m_shutdown = ShutdownResult::None;
};

} // namespace anomaly

#pragma once

// El tablero de reles del refrigerante. Port de
// `Proyectos godot/AN0MALY/scripts/coolant_routing.gd`.
//
// El circuito son kCols bancos de rele en fila; cada banco tiene kRows canales y
// solo UNO puede estar cerrado. El refrigerante entra por la izquierda, pasa de
// banco en banco y sale por la derecha, PERO solo salta entre bancos vecinos si
// los canales elegidos estan pegados (la misma fila o una de diferencia).
//
//   IN =[1]===[1]   [ ]   [ ]   [ ]= OUT      <- cortado entre el 2do y el 3ro
//         [ ]   [ ]=[2]===[2]===[2]
//
// Durante el derretimiento los canales se queman de a uno (`BurnOne`). Un canal
// quemado no se puede elegir, asi que el jugador tiene que rehacer el camino; y
// mientras no haya camino, el escudo se queda sin caudal (`ReactorSim` lo lee).
//
// SIN EL MOTOR, y aqui con mas motivo que en ningun otro sitio de `Core/`.
//
// En el original esto es un nodo de la escena, y lo es por una razon que el
// propio archivo dice: para que `reactor_sim.gd` pueda leer el estado sin
// depender de la pantalla que lo dibuja. Aqui esa separacion la da la capa: el
// tablero es dominio, el monitor derecho lo pinta y lo opera, y el reactor lo
// lee. Ninguno de los tres sabe del otro mas que por esta clase.
//
// Y lo que hay que comprobar de el es justo lo que una partida no deja
// comprobar: que `BurnOne` NUNCA deje el circuito sin solucion (salvo que se le
// pida), sobre miles de secuencias de quemado distintas. Jugandolo saldria una
// por derretimiento - tres minutos cada una.
//
// EL AZAR ES PROPIO Y SEMBRADO, por lo mismo que en `CrisisWatch`: una prueba
// que corre dos veces tiene que dar lo mismo las dos, y `rand()` lo comparte
// cualquiera que lo haya tocado antes. El original baraja con el generador
// global de Godot; el resultado jugado es el mismo (un canal libre al azar), lo
// que cambia es que aqui se puede repetir.

#include "Event.h"

#include <array>

namespace anomaly {

class CoolantGrid {
public:
    static constexpr int kCols = 5;
    static constexpr int kRows = 3;

    // Una celda del tablero. `col < 0` = ninguna (lo que devuelve `BurnOne`
    // cuando no quemo nada).
    struct Cell {
        int col = -1;
        int row = -1;
        bool Valid() const { return col >= 0; }
    };

    CoolantGrid() { Reset(); }

    // Todo sano, el canal del medio elegido en cada banco, y fuera de juego.
    void Reset();

    // Lo pone en juego: el arranque del derretimiento. Empieza de cero.
    void Start();
    // Lo saca de juego sin tocar lo quemado: al estabilizar, al ahogar el
    // derretimiento con la purga, al detonar. Fuera de juego el reactor no lo
    // mira, asi que da igual como haya quedado.
    void Stop();

    bool Active() const { return m_active; }

    // Hay camino de la entrada a la salida ahora mismo.
    bool Flow() const { return m_flow; }

    // Elige el canal `row` del banco `col`. False si esta quemado, fuera de
    // rango, o ya era el elegido - en el original eso ultimo tambien es false,
    // y es lo que evita un "clic" de rele por apretar lo que ya estaba.
    bool Select(int col, int row);

    // Quema un canal libre al azar. Por defecto solo quema uno que DEJE algun
    // camino posible; con `force`, quema aunque el circuito quede sin solucion
    // (el acto III del derretimiento: ahi ya no tiene que haber salida).
    //
    // Si el canal quemado era el elegido de su banco, la eleccion salta al
    // primero sano de ese banco. No arregla el camino - casi nunca lo arregla -
    // pero deja la pantalla diciendo la verdad: un rele quemado no puede estar
    // cerrado.
    Cell BurnOne(bool force = false);

    bool IsBurned(int col, int row) const;
    int Selected(int col) const;
    int BurnedCount() const;

    // Todavia existe ALGUN camino valido, se haya elegido o no.
    bool Solvable() const;

    // El generador del quemado. Lo siembra quien quiera una secuencia concreta
    // (las pruebas); la partida usa la de siempre.
    void Seed(unsigned int seed) { m_seed = seed; }

    // `flow_changed` del original: cambio si hay camino. Lo oye el monitor, y
    // el dia que llegue el sintetizador, el sonido.
    Event<bool> flowChanged;
    // Un canal se quemo (para el "breaker_off" del original).
    Event<Cell> burned;
    // El jugador cerro un canal (para el "lever_tick").
    Event<Cell> selected;

private:
    bool PathOk() const;
    void UpdateFlow();
    unsigned int NextRandom();

    std::array<int, kCols> m_selected{};
    std::array<std::array<bool, kRows>, kCols> m_burned{};
    bool m_active = false;
    bool m_flow = true;
    unsigned int m_seed = 0xc0011u;
};

} // namespace anomaly

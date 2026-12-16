#pragma once

// La capa 2 de docs/01-arquitectura.md: lo unico del juego que puede incluir
// cabeceras del motor, y el sitio donde viven las piezas del dominio que todo
// el mundo comparte.
//
// POR QUE HAY SINGLETONS AQUI Y NO OBJETOS PASADOS DE MANO EN MANO
//
// En Godot, `phase_button.gd` recibia su `ControlPanel` por `@export`: el
// editor guardaba un NodePath en la escena y el nodo llegaba resuelto. Aqui no
// existe eso - un `IScript` recibe su `gameObject` y nada mas, y una escena no
// guarda campos por script. Las dos alternativas honestas eran:
//
//   a) que cada script se busque el panel por ruta de nombres cada frame, o
//   b) un punto de encuentro con nombre, en el codigo del juego.
//
// (a) ata la logica a como se llaman los nodos hoy, y falla en silencio el dia
// que alguien renombra uno. (b) es esto. No es estado global "porque si": es
// el reemplazo del cableado que el editor de Godot hacia y este todavia no
// hace. El dia que el motor tenga campos serializados por script, esto se
// vacia sin tocar el dominio - que es exactamente por que `Core/` no sabe que
// existe.
//
// EL REGISTRO DE INTERACTUABLES resuelve el otro lado del mismo problema: el
// picking devuelve un `GameObject*`, y quien tiene que enterarse es la
// instancia de script atada a el. El motor no ofrece "dame los scripts de este
// objeto", asi que cada script se anota al arrancar y se borra al morir.

#include "../Core/ControlPanel.h"
#include "../Core/CoolantGrid.h"
#include "../Core/CrisisWatch.h"
#include "../Core/EmergencyConsole.h"
#include "../Core/Endings.h"
#include "../Core/ReactorSim.h"

#include "Engine/Scene/Raycast.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace anomaly {

// Lo que el puntero le puede hacer a una pieza de la sala. Es el mismo
// contrato que `clickable.gd` tenia con `pixel_display.gd`, con los mismos
// nombres, para que comparar los dos archivos siga siendo posible.
class Interactable {
public:
    virtual ~Interactable() = default;

    // False = no responde (fuera de la vista donde se usa, o bloqueado por el
    // panel). Un interactuable apagado no recibe hover ni clics, pero SIGUE
    // tapando el rayo: es geometria, y hacerlo transparente al clic haria que
    // se pudiera apretar el boton de atras a traves de el.
    virtual bool InteractEnabled() const { return true; }

    virtual void OnPointerEnter() {}
    virtual void OnPointerExit() {}

    // Cada frame mientras el puntero esta encima, entre el Enter y el Exit.
    //
    // Casi ninguna pieza de la sala lo necesita: un boton solo quiere saber si
    // el puntero esta encima, y eso ya lo dicen Enter y Exit. Lo necesita una
    // PANTALLA, que no es una pieza sino muchas - el CRT tiene botones,
    // pestanas y barras de volumen dentro de una misma malla, y cual esta
    // debajo del cursor cambia sin que el puntero entre ni salga de nada.
    virtual void OnPointerOver(const strace::RaycastHit& hit) { (void)hit; }

    // EL ACIERTO ENTERO Y NO SOLO EL PUNTO, desde que el CRT es una pantalla.
    //
    // `hit.point` es el metro y medio de mundo donde el rayo pego, que es lo
    // que necesita una palanca. Una pantalla necesita otra cosa: `hit.uv`, la
    // coordenada de textura interpolada, que con el mapa de la pantalla da el
    // TEXEL - o sea el pixel de interfaz que el jugador acaba de tocar. Pasar
    // solo el punto obligaria a cada pantalla a rehacer la proyeccion del
    // mundo a su plano, que es justo la cuenta que el picking ya hizo.
    virtual void OnClicked(const strace::RaycastHit& hit) { (void)hit; }

    // True = me quedo con el puntero hasta que lo suelten (una palanca). False
    // = esto no se arrastra, tratalo como un clic.
    virtual bool OnDragStart(const strace::RaycastHit& hit) {
        (void)hit;
        return false;
    }
    virtual void OnDrag(const strace::Ray& ray) { (void)ray; }
    virtual void OnDragEnd() {}
    virtual void OnWheel(int direction) { (void)direction; }
};

class GameWorld {
public:
    static ControlPanel& Panel();
    static ReactorSim& Sim();
    // El tablero de reles. Vive aqui y no dentro del monitor que lo dibuja por
    // lo mismo que en el original era un nodo aparte: el reactor lo LEE, y el
    // reactor no puede depender de una pantalla.
    static CoolantGrid& Routing();
    // La vigilancia de la crisis y la consola de emergencia. Aqui y no dentro
    // de quien las tickea por lo mismo que el panel: las preguntan piezas que
    // no se conocen entre si - el boton de apertura quiere saber si hay un
    // desastre, el director quiere saber si alguien purgo.
    static CrisisWatch& Crisis();
    static EmergencyConsole& Emergency();

    // Los finales vistos. Sobreviven a la partida Y al juego: se leen del disco
    // la primera vez que alguien pregunta y se escriben cada vez que uno es
    // nuevo (Services/SaveData). `Reset` NO los toca - una partida nueva no
    // borra lo que el jugador ya vio; para eso esta el RESET del CRT.
    static Endings& EndingsLedger();
    // Desbloquea y guarda. True si era nuevo.
    static bool UnlockEnding(const std::string& id);
    // Mientras corre la suite, los finales que las pruebas fuerzan no pueden
    // ir al archivo del jugador: se guardan en uno aparte.
    static void SetEndingsSandbox(bool sandbox);
    // El RESET de la pagina ENDINGS: olvida los finales y lo deja en disco.
    static void ResetEndings();

    // Lo que la consola de emergencia necesita saber del mundo AHORA. Una sola
    // definicion para el boton que pregunta si se puede apretar y para el que
    // aprieta: con dos, el boton se encenderia con una regla y actuaria con
    // otra.
    static EmergencyInputs EmergencyNow();

    // Al empezar a jugar. Hace falta de verdad: el estado de `Scripts.dll`
    // sobrevive a Detener y volver a dar a Play dentro del mismo Editor, asi
    // que sin esto la segunda partida empieza con las tres fases hechas.
    static void Reset();

    static void Register(const strace::GameObject* node, Interactable* target);
    static void Unregister(const strace::GameObject* node);
    static Interactable* Find(const strace::GameObject* node);
    static int RegisteredCount();

    // Los scripts que marcan una pieza como tocable. Es lo que
    // `HasAnyScript(...)` necesita, y esta aqui y no repetido en cada sitio
    // porque el dia que se agregue `PurgeButton` (R6) el unico cambio tiene
    // que ser esta lista.
    static const std::vector<std::string>& InteractableScripts();

private:
    GameWorld() = delete;
};

} // namespace anomaly

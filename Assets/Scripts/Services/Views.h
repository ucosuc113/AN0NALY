#pragma once

// Las vistas de camara, en la version minima que R1 necesita.
//
// QUE ES Y QUE NO ES
//
// `camera_views.gd` son 256 lineas: transiciones tapando la pantalla, vistas
// anidadas con su propio BACK, pantalla partida, grupos que se recorren con
// las flechas, modo cinematica, sacudidas. Todo eso es de la shell del juego,
// o sea R7.
//
// Esto es lo unico de ahi sin lo cual R1 no existe: poder estar EN el panel.
// Tres marcadores (Room, Window, Panel), un salto de camara, y volver. Se deja
// deliberadamente corto en vez de portar el archivo entero, porque portar el
// resto ahora seria escribir a ciegas las partes que dependen de cosas que el
// motor todavia no tiene (el tapado de pantalla necesita M4).
//
// La camara NUNCA se desliza entre vistas, y eso si es del diseno del juego: la
// pantalla se tapa, la camara salta y se destapa. Aqui todavia no hay tapado,
// asi que por ahora es un corte seco.

#include <DirectXMath.h>

#include <string>

namespace strace {
struct GameObject;
}

namespace anomaly {

class Views {
public:
    // La instala el script CameraViews al arrancar.
    static void SetContext(strace::GameObject* camera, strace::GameObject* viewsRoot);
    static void ClearContext();
    static bool Ready();

    // Nombre de un hijo del nodo CameraViews, o de una vista registrada
    // (ver Register). False si no existe.
    static bool GoTo(const std::string& view);
    // Vuelve a la vista de casa (Room).
    static void Back();

    static bool Has(const std::string& view);

    // --- Vistas que no pueden ser un marcador de la escena ----------------
    //
    // `register_view` del original, y existe por la misma razon: los tres
    // planos de la cinematica de la fase 2 estan definidos RELATIVOS al escudo
    // ("un metro a la derecha, mirandolo"), asi que hornearlos como marcadores
    // seria copiar a mano unos angulos que dejan de ser correctos el dia que
    // alguien mueve el escudo cinco centimetros - y el sintoma seria un plano
    // que ya no encuadra lo que existe para encuadrar.
    //
    // La rotacion se calcula de la direccion de la mirada, con la convencion
    // del motor: rotacion (0,0,0) mira hacia +Z con +Y arriba.
    //
    // Se guardan en una tabla y NO se agregan al arbol como hace Godot: crear
    // nodos en la escena durante la partida es la unica cosa que el resto de
    // este juego no hace en ningun sitio, y no hay por que empezar aqui.
    //
    // `parent` es la vista a la que vuelve BACK desde esta (vacio = la de
    // casa). Es lo que permite anidar enfoques: dentro de la sala de emergencia
    // se entra a la consola o a un monitor, y BACK tiene que devolver a la sala
    // de emergencia, no a la otra punta del mapa. En el original es el mismo
    // tercer argumento de `register_view`.
    static void Register(const std::string& view, const DirectX::XMFLOAT3& eye,
                         const DirectX::XMFLOAT3& target, const std::string& parent = {});

    // La vista a la que vuelve BACK desde `view`: su padre, o la de casa.
    static std::string ParentOf(const std::string& view);

    // Al empezar una partida: las vistas registradas por la corrida anterior
    // apuntan a donde estaba el escudo entonces.
    static void ClearRegistered();

    // --- Empuje y sacudida ------------------------------------------------
    //
    // Las dos son un desplazamiento SOBRE la vista actual, no una vista nueva:
    // un corte las borra, que es lo que hace que la camara no arrastre el
    // empuje del plano anterior al siguiente.
    //
    // Sin tweens ni corrutinas a proposito. Un tween necesita un dueno del que
    // colgar, y este servicio no tiene nodo propio; y las dos cosas son un
    // desplazamiento que se recalcula cada frame de todas formas. Con aritmetica
    // en Update, `StopDolly` es poner un numero en cero en vez de guardar un
    // identificador de corrutina para cancelarlo.

    // Empuje lento desde la vista actual, en su espacio LOCAL (el `dolly` del
    // original: X a la derecha, Y arriba, Z hacia donde mira).
    static void Dolly(const DirectX::XMFLOAT3& localOffset, float seconds);
    static void StopDolly();

    // Sacudida que decae. `amount` en metros, como el `strength` del original.
    static void Shake(float amount = 0.004f, float seconds = 0.18f);

    // Una vez por frame, desde la direccion. Es quien mueve el empuje y la
    // sacudida; sin el, las dos se quedan quietas y la vista es el corte seco
    // de siempre.
    static void Update(float deltaSeconds);

    // Lo que se mide: cuanto se ha desplazado la camara de su marcador.
    static float OffsetFromView();

    // En una secuencia: sin vuelta atras. El jugador no puede salirse de una
    // cinematica con la tecla de siempre, que es lo que `cinematic` hace en el
    // original.
    static void SetCinematic(bool on);
    static bool Cinematic();

    static const std::string& Current();
    static const std::string& Home();
    static bool AtHome();

private:
    Views() = delete;
};

} // namespace anomaly

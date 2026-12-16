#pragma once

// Puntos de referencia sacados de la GEOMETRIA, y del mundo al pixel.
//
// Las placas de las palancas traen los numeros 1..5 y el simbolo de esa
// palanca como submallas propias. Godot los usaba igual: `lever_handle.gd` mide
// el riel entre el centro del "1" y el del "5", y `panel_hud.gd` ancla el
// medidor y la etiqueta a esos mismos puntos. Estaban los dos leyendo la misma
// geometria por su cuenta, asi que aqui es una sola funcion.
//
// POR QUE DE LA MALLA Y NO DE UNA TABLA DE NUMEROS
//
// Porque asi mover la placa en el editor mueve tambien el medidor que la
// etiqueta encima. Una constante se desincroniza la primera vez que alguien
// toca el modelo, y el sintoma - el "5" dibujado y el tope del medidor en
// sitios distintos - se lee como un error de arte y no lo es.

#include "Engine/Scene/GameObject.h"

#include <DirectXMath.h>
#include <string_view>

namespace anomaly {

// El centro de la submalla cuyo material se llama `materialName`, en el mundo.
bool SubmeshCenterWorld(const strace::GameObject& node, std::string_view materialName,
                        DirectX::XMFLOAT3& out);

// La caja de esa misma submalla en espacio del MODELO. Es el `_surface_aabb` de
// laser_emitter.gd: de ahi salen el eje y el largo del nucleo de plasma, y el
// centro y el radio de la recamara donde va la bola. Medido de la malla y no
// escrito a mano, para que reimportar el emisor no deje el plasma llenandose
// fuera de su tubo.
bool SubmeshBoundsLocal(const strace::GameObject& node, std::string_view materialName,
                        DirectX::XMFLOAT3& lo, DirectX::XMFLOAT3& hi);

// El centro del quad del SIMBOLO de una placa.
//
// En Godot la submalla se reconocia por el nombre de su textura
// ("LateralEnergia"), pero al pasar a `.strmesh` lo que sobrevive es el nombre
// del MATERIAL, que en estas placas es un "Material.017" sin significado y
// distinto en cada una. Asi que se reconoce por la forma, que si es estable:
// de las seis submallas de dos triangulos que tiene una placa, cinco son los
// numeros "1".."5" y la sexta es el simbolo.
bool IconQuadCenterWorld(const strace::GameObject& node, DirectX::XMFLOAT3& out);

// El centro de la caja de la malla entera, en el mundo. Para anclar algo a un
// objeto cuyo origen de nodo, que viene del FBX, esta lejos de su geometria.
bool MeshCenterWorld(const strace::GameObject& node, DirectX::XMFLOAT3& out);

// Lo mismo pero de un subarbol: la caja de este nodo y la de sus hijos.
bool SubtreeCenterWorld(const strace::GameObject& node, DirectX::XMFLOAT3& out);

// La caja entera de un subarbol, en el mundo. Es el `_box()` de
// emergency_room.gd: de ahi salen el encuadre de cada vista de la sala, cuanto
// sube la puerta (su propia altura) y el pivote de cada switch.
//
// Hace falta por como vienen estas mallas del convertidor: el nodo esta en el
// origen y la geometria a metro y medio de el, asi que girar "el nodo" haria
// orbitar la pieza alrededor del centro de la sala.
bool SubtreeBoundsWorld(const strace::GameObject& node, DirectX::XMFLOAT3& lo, DirectX::XMFLOAT3& hi);

// El indice de la submalla cuyo material se llama asi, o -1.
int SubmeshNamed(const strace::GameObject& node, std::string_view materialName);

// El plano de una submalla en el mundo: su centro, la normal de su CARA (la que
// el descarte de caras traseras dibuja, o sea la que mira a quien la ve), el
// "arriba" de esa cara y cuanto mide en los dos ejes, en metros.
//
// Para poner una camara de frente a una pantalla a la distancia justa (ver las
// vistas de los monitores de la sala de emergencia). Es la misma cuenta que
// `Screens` hace para medir el mapa UV - normal por el orden de los vertices,
// arriba por el Y del mundo -, asi que la camara y el contenido se ponen de
// acuerdo en que es "derecho".
struct SurfacePlane {
    DirectX::XMFLOAT3 center{};
    DirectX::XMFLOAT3 normal{};
    DirectX::XMFLOAT3 up{};
    float width = 0.0f;
    float height = 0.0f;
};
bool SubmeshPlaneWorld(const strace::GameObject& node, int submesh, SurfacePlane& out);

// El indice de la submalla que es la PANTALLA de un monitor.
//
// Un monitor de AN0MALY es una sola malla: la carcasa y, dentro, un quad de dos
// triangulos que es el cristal. Sin distinguirlos, encender un monitor le
// pintaria la telemetria tambien al plastico.
//
// Se busca primero por NOMBRE DE MATERIAL, "Material.022", y esto merece una
// nota porque parece un numero magico y no lo es: es el mismo nombre que usa
// `info_monitor.gd` en Godot (`screen_material` por defecto), o sea que el
// original ya identificaba la pantalla asi y el convertidor lo conservo. Los
// cuatro monitores lo comparten.
//
// Si no aparece, se cae a reconocerlo por la FORMA: el unico quad de dos
// triangulos de la malla. -1 si no hay ninguno o si hay mas de uno, que es
// cuando adivinar seria peor que no hacer nada.
int ScreenQuadSubmesh(const strace::GameObject& node);

// Del mundo al pixel, con la MISMA matriz con la que se dibujo el viewport.
// Es la vuelta de `ScreenPointToRay`, y vale la misma advertencia: si la matriz
// no es la misma, la etiqueta no queda sobre la pieza que etiqueta.
//
// False si el punto cae detras de la camara, que es cuando proyectarlo daria
// una posicion espejada en vez de ninguna.
bool WorldToScreen(const DirectX::XMMATRIX& viewProj, const DirectX::XMFLOAT3& point, float viewportWidth,
                   float viewportHeight, DirectX::XMFLOAT2& out);

// Del acierto del rayo al PIXEL de una pantalla en vivo.
//
// `hit.uv` es la coordenada de textura del modelo, y esa NO es la de la
// pantalla: el cristal usa un parche del atlas con el que se pinto la malla, y
// con los ejes cambiados. El motor ya mide ese mapa al colgar la pantalla y lo
// guarda en la atadura (`ScreenBinding::uvMatrix/uvOffset`), que es el mismo
// que el shader aplica para dibujar.
//
// Aplicar ESE mapa y no uno propio es lo que hace que el pixel que se toca sea
// el pixel que se ve. Con dos cuentas distintas -una para dibujar y otra para
// clicar- el boton se pinta en un sitio y responde en otro, y la diferencia es
// del tamano del error, o sea invisible hasta que alguien intenta apretarlo.
//
// False si el objeto no tiene pantalla atada, o si el texel cae fuera de ella.
bool ScreenTexelAt(const strace::GameObject& node, const DirectX::XMFLOAT2& meshUv, int screenWidth,
                   int screenHeight, int& outX, int& outY);

} // namespace anomaly

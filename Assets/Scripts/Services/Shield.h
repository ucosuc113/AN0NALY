#pragma once

// El escudo gravitatorio de la fase 2. Port PARCIAL de
// `Proyectos godot/AN0MALY/scripts/gravity_shield.gd`.
//
// Es la esfera muy transparente que se forma donde convergen los siete
// emisores, con una semilla de energia en el centro - el mismo punto donde la
// fase 3 hace nacer la singularidad.
//
// QUE SE PORTA Y QUE NO, Y POR QUE ES LA QUINTA VEZ
//
// El original son 250 lineas y casi todas hablan con TRES shaders por
// instancia: el escudo (con sus parametros `build`, `density`, `flash` y cuatro
// `ripple_*`), la bola de plasma de la semilla y su halo. El motor no tiene
// override de material por instancia: un `.strmat` se cachea POR RUTA y lo
// comparten todos los objetos que lo nombren, y un script no alcanza el
// `MaterialCache` de ninguna forma. Es el mismo hueco que deja blanca la
// carcasa de un monitor, que impide el resaltado al pasar el puntero, que dejo
// a los emisores sin su bola de plasma y que impide barrer las tiras de la
// pared.
//
// Lo que un script SI puede mover es el transform, el `active` y las LUCES. Y
// da la casualidad de que eso es la mitad de este efecto, no un resto:
//
//   compression  el escudo se achica un cuarto  -> escala del casco
//   seed_size    la semilla crece de 4 a 24 cm  -> escala de la semilla
//   density      el campo se carga
//   seed_energy  la semilla brilla               -> la LUZ del centro, que es
//   flash        destellos en cada golpe            lo que la sala ve de todo
//                                                   esto
//
// O sea: lo que en Godot es un shader pintando el aire, aqui es una luz de
// verdad iluminando los emisores y la pared del fondo. Es exactamente el mismo
// intercambio que `OutsidePower` documenta - "las luces REALES si se portan
// enteras, y son la mitad que se ve" - y el resultado no es un escudo a medias
// sino un escudo sin su reticula.
//
// LA RETICULA Y LAS ONDAS YA SE PINTAN (2026-09-25)
//
// Cuando esto se escribio, `build` y `ripple` no tenian por donde llegar al
// shader y se quedaron llevando la cuenta, anotados para el dia que se
// pudieran pintar. Ese dia llego: `SceneService::Materials()` da el
// `MaterialCache`, asi que este servicio escribe los `UserParams` del
// `.strmat` del escudo una vez por frame y `Assets/Shaders/Shield.hlsl` los
// lee.
//
// Es POR RUTA, no por instancia - todos los objetos que nombren ese `.strmat`
// verian lo mismo - y para el escudo alcanza, porque es una pieza unica con su
// material propio. Lo que sigue sin resolverse es el caso de dos objetos que
// comparten material y tienen que verse distinto.
//
// `tint_to`, `shatter` y `brightness` llegaron con R6-d: el escudo se tine de
// rojo al empezar el derretimiento, de hielo con la purga, de azul al
// estabilizar, y estalla en el climax.
//
// NO ES UN SCRIPT, igual que `OutsidePower` y por la misma razon: hay UN
// escudo, no uno por objeto, y todo lo que necesita son los tres hijos de
// `Outside/GravityShield`, que encuentra solo. Un script ahi seria un sitio mas
// donde olvidarse de ponerlo.

#include "Engine/Gameplay/Tween.h"

#include <DirectXMath.h>

namespace strace {
struct GameObject;
}

namespace anomaly {

class Shield {
public:
    // Busca el nodo del escudo y sus piezas, y lo deja escondido y en cero. Lo
    // llama la direccion al empezar una partida; sin esto el escudo arranca
    // visible, que es como si la fase 2 ya hubiera pasado.
    //
    // `owner` es el nodo del que cuelgan los tweens, por lo mismo que en
    // `Music::Install`: el motor insiste en que una corrutina lleve dueno para
    // que muera con el objeto, y un servicio sin nodo propio tiene que pedirlo
    // prestado.
    static void Install(strace::GameObject* owner);

    // True cuando las tres piezas estan. False = la escena no las trae, y
    // entonces todo lo de abajo no hace nada (y lo dice una vez en el log).
    static bool Ready();

    // Una vez por frame, desde la direccion. Es donde decae el destello y late
    // la semilla - las dos unicas cosas que este servicio hace por su cuenta.
    static void Update(float deltaSeconds);

    static void Show();
    static void Hide();
    static bool Visible();

    // El centro del escudo en el mundo. Es a donde apuntan los siete emisores y
    // a donde va el haz: `fire(shield.global_position)` en el original.
    static DirectX::XMFLOAT3 Center();

    // --- Lo que la cinematica le pide -------------------------------------
    //
    // Ninguna se espera: en el original son `create_tween()` sueltos y la
    // secuencia sigue en el mismo frame. Devolver una corrutina que casi nadie
    // esperaria seria invitar a olvidarse del `co_await` justo donde no hace
    // falta.

    // La semilla: tamano en METROS y energia (0..2,2 en el original). Las dos
    // juntas, que es como la pide casi todo.
    static void SeedTo(float size, float energy, float seconds);

    // Y por separado, con su curva. Hace falta para la IMPLOSION de la fase 3:
    // alli el brillo se va en 5 s con una curva y el tamano en 5,5 con otra, y
    // esa diferencia ES el efecto - la semilla se apaga despacio y al final se
    // derrumba, que es lo que hace que parezca que algo se la esta tragando.
    // Con una sola duracion y una sola curva, se desinfla.
    static void SeedSizeTo(float size, float seconds, strace::Transition transition,
                           strace::Easing easing);
    static void SeedEnergyTo(float energy, float seconds, strace::Transition transition,
                             strace::Easing easing);

    // El escudo se carga (0..1).
    static void DensityTo(float value, float seconds);

    // Se comprime: se achica un cuarto (0..1).
    static void CompressTo(float value, float seconds);

    // Destello. Se acumula por el maximo, como en el original: dos golpes
    // seguidos no suman un fogonazo del doble.
    static void Flash(float amount = 1.0f);

    // --- La crisis (R6-d) --------------------------------------------------
    // El color del campo y el del borde, fundidos en `seconds`.
    static void TintTo(const DirectX::XMFLOAT3& color, const DirectX::XMFLOAT3& rim, float seconds);
    // Cuanto se ve en total (1,5 es el del original).
    static void BrightnessTo(float value, float seconds);
    // Se rompe: destello, fragmentos que salen volando y el campo se apaga.
    static void Shatter();
    static DirectX::XMFLOAT3 Color();
    static float Brightness();
    // Con REDUCE FLASHING los destellos se quedan en un tercio.
    static void SetCalm(bool calm);

    // La reticula se teje (0..1).
    static void BuildTo(float value, float seconds);

    // Una onda que cruza la esfera desde una direccion. Sin argumento sale de
    // una direccion al azar, que es lo que hacen diez de las trece llamadas del
    // original (`_random_dir`); las otras tres vienen del emisor que disparo.
    //
    // HAY CUATRO HUECOS Y SE REUSAN EN CIRCULO, como en el original. No es una
    // limitacion que haya que quitar: son cuatro `float4` del material, y con
    // mas de cuatro frentes a la vez la esfera se lee como ruido en vez de como
    // golpes.
    static void Ripple();
    static void Ripple(const DirectX::XMFLOAT3& direction);

    // --- Lo que se mide ---------------------------------------------------

    static float Density();
    static float Build();
    static float Compression();
    // OJO: puede quedar un pelo NEGATIVO, y es correcto. El tamano de la
    // semilla se mueve con la curva Back, que se pasa del destino a proposito -
    // eso es lo que hace que la semilla crezca con un golpe en vez de inflarse -
    // asi que un `SeedTo(0, ...)` la deja unas milesimas por debajo de cero
    // antes de asentarse. Es la misma curva del original, y alli pasa lo mismo.
    //
    // Lo que se dibuja NO puede ser negativo, y de eso se encarga `Apply`: la
    // escala va sujeta a 0,0001 y la semilla se apaga por debajo de un
    // milimetro. Quien LEA este valor tiene que contar con el signo.
    static float SeedSize();
    static float SeedEnergy();
    static float FlashAmount();
    static int Ripples();

    // Cuantas ondas hay vivas ahora mismo (0..4). Lo lee la comprobacion: que
    // se hayan PEDIDO trece ondas y que alguna llegue a estar viva son dos
    // cosas distintas, y la segunda es la que dice que se pintan.
    static int RipplesAlive();

    // True si el servicio esta escribiendo el material de verdad. False
    // significa que el shader se esta animando solo con `Time.x`, que es
    // exactamente como se veia antes de que existiera `SceneService::
    // Materials()` - y se ve parecido, que es lo que lo hace peligroso.
    static bool DrivingMaterial();

    // La intensidad de la luz del centro. Es lo que hace comprobable que todo
    // esto llegue a la sala: un escudo que se forma sin iluminar nada es un
    // escudo que no esta.
    static float GlowIntensity();

private:
    Shield() = delete;
};

} // namespace anomaly

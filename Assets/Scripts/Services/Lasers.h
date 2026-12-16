#pragma once

// Los emisores de laser, vistos por quien los dirige y por quien los muestra.
//
// Dos consumidores, y por eso esto es una interfaz y no un script suelto:
//
//   - La SECUENCIA de la fase 1 los hace salir y encender, escalonados.
//   - El MONITOR CENTRAL dibuja el esquema de la camara leyendo en que estado
//     esta cada uno.
//
// El registro es el mismo patron que `Monitors` y que los interactuables de
// `GameWorld`: una secuencia no puede recibir punteros a instancias de script,
// asi que cada emisor se anota al arrancar y quien los necesita los busca.
//
// El ORDEN importa y es el de la escena: en el esquema del monitor central, el
// primer lateral es el del fondo y los otros dos los de las paredes. Por eso el
// registro devuelve vectores y no un conjunto.

#include "Engine/Gameplay/Coroutine.h"

#include <DirectXMath.h>

namespace strace {
struct GameObject;
}

#include <vector>

namespace anomaly {

// Lo que el monitor central pinta de cada emisor.
enum class LaserStage { Hidden, Rising, Ready, Online };

enum class LaserKind { Lateral, Diagonal };

const char* LaserStageName(LaserStage stage);

class Laser {
public:
    virtual ~Laser() = default;

    virtual LaserStage Stage() const = 0;
    virtual LaserKind Kind() const = 0;

    // Sale de la pared y se traba. Se espera.
    virtual strace::Co Rise() = 0;
    // Enciende el plasma. Se espera.
    virtual strace::Co Ignite() = 0;

    virtual void HideRetracted() = 0;

    // --- Lo que la fase 2 les pide -----------------------------------------
    //
    // En Godot estos cuatro mueven la BOLA DE PLASMA: su carga, su brillo, el
    // grosor del haz. Eso son cinco materiales de shader por instancia y el
    // motor no los tiene (ver View/LaserEmitter.cpp). Pero los emisores SI
    // traen una luz de verdad en la escena convertida
    // (`.../Inferior/OmniLight3D`, alcance 17 cm: el resplandor del cabezal), y
    // esa luz es lo que un script puede mover.
    //
    // Asi que lo que en el original es plasma pintado aqui es la luz del
    // cabezal y la velocidad de los anillos. Se pierde la forma del haz; no se
    // pierde que un golpe de bombo se VEA en los siete emisores a la vez, que
    // es para lo que la cinematica los llama.

    // El nivel de haz: 0 apagado, 1 normal, hasta 1,8 en el climax. Se llega en
    // `seconds`. Mueve la intensidad del HAZ y la luz del cabezal con el.
    virtual void SetBeam(float power, float seconds) = 0;

    // DISPARA el haz hacia `target`: crece desde el cabezal en `grow` segundos,
    // arranca con un destello de 2,5 veces `intensity` y baja a ella. Es el
    // `fire()` del original, y lleva su golpe (`Pulse`) incluido.
    //
    // El haz sale de la punta, sobre el eje del emisor, y se ORIENTA hacia el
    // objetivo: los laterales apuntan al centro del escudo, pero los diagonales
    // se desvian hasta 14,5 grados, y un haz por el eje pasaria de largo.
    virtual void Fire(const DirectX::XMFLOAT3& target, float intensity, float grow = 0.18f) = 0;

    // La carga del plasma (0..1,3): aqui, la velocidad de los anillos.
    virtual void ChargeUp(float level, float seconds) = 0;

    // Un golpe: la luz salta y los anillos se sacuden, y decae solo. Es el
    // `pulse` del original, que en la fase 2 va en cada bombo.
    virtual void Pulse(float amount) = 0;

    // El multiplicador de la luz, que es lo que la direccion de luces baja para
    // que el escudo resalte (`set_light_scale` en lighting_director.gd).
    virtual void SetLightScale(float scale, float seconds) = 0;

    // --- Lo que la crisis les pide (R6) ------------------------------------

    // El SOBRECALENTAMIENTO, 0..1. En el original (`overload` en
    // laser_emitter.gd) tine el plasma de rojo, y son cinco materiales de shader
    // por instancia: el mismo hueco que ya deja el resto de esta interfaz.
    //
    // Aqui tine la LUZ DEL CABEZAL, por la misma razon y con el mismo
    // intercambio que `SetBeam`: se pierde que la bola de plasma se ponga roja,
    // no se pierde que la sala entera se tina de rojo cuando el nucleo se pasa de
    // vueltas - que es para lo que la crisis lo llama. Y la luz es de verdad, asi
    // que tine tambien las paredes.
    //
    // Es un ESTADO y no un golpe: se pone cada frame con el calor que haya, y
    // volver a cero lo apaga.
    virtual void SetOverload(float value) = 0;
    virtual float Overload() const = 0;

    // Retine el emisor entero: plasma, bola, halo, tiras, luz y haz. Es el
    // `recolor` del original, que el apagado de emergencia usa para pasar los
    // laterales a NARANJA: ahi dejan de contener la singularidad y pasan a
    // cortarla, y el color es lo que lo cuenta.
    virtual void Recolor(const DirectX::XMFLOAT3& deep, const DirectX::XMFLOAT3& mid, const DirectX::XMFLOAT3& hot,
                         const DirectX::XMFLOAT3& light) = 0;
    // El color de su luz (el tinte de los cercos y de lo que se traga).
    virtual DirectX::XMFLOAT3 LightColor() const = 0;

    // Cuantos METROS antes del objetivo se corta el haz. La fase 3 lo usa para
    // que los haces no atraviesen el horizonte (`beam_stop`); el climax y los
    // finales lo vuelven a cero.
    virtual void SetBeamStop(float meters) = 0;

    // Un chispazo suelto en un punto al azar del cuerpo (golpes de la onda).
    virtual void Spark(float strength) = 0;

    // --- Lo que el agujero negro le hace (R6-c) -----------------------------
    //
    // No se lo traga entero: le arranca las piezas de a una. Las tres de arriba
    // en cualquier orden y el cuerpo (`Inferior`) siempre al final, porque ahi
    // vive el nucleo. Con la PRIMERA pieza el emisor deja de disparar, y eso es
    // lo que hace que cada pieza perdida acerque el punto de no retorno: el
    // aborto del derretimiento pide emisores disparando.

    virtual strace::GameObject* Node() const = 0;
    virtual std::vector<strace::GameObject*> LooseParts() const = 0;
    virtual strace::GameObject* BodyPart() const = 0;
    virtual int Torn() const = 0;
    virtual bool Dead() const = 0;
    // Sigue disparando: no le falta ninguna pieza.
    virtual bool Operational() const = 0;
    // Le arrancaron `part` (la copia que cae la anima Hunger; esto esconde la
    // pieza y le cuenta al emisor lo que perdio).
    virtual void TearOff(strace::GameObject* part) = 0;
    // El jugador la reengancho a tiempo: los clamps muerden.
    virtual void ClampPart(strace::GameObject* part) = 0;
    // Vuelve a su sitio (estabilizacion). Con todas puestas, el haz vuelve.
    virtual void RestorePart(strace::GameObject* part) = 0;
    // El temblor de una pieza mientras el agujero tira de ella, en el espacio
    // LOCAL del emisor. Cero la deja quieta.
    virtual void ShakePart(strace::GameObject* part, const DirectX::XMFLOAT3& offset) = 0;
    virtual void ClearShakes() = 0;
    // Cuanto mide un metro en unidades locales del emisor.
    virtual float LocalUnit() const = 0;
    // Tragado entero (la copia la anima Hunger) / de vuelta.
    virtual void Swallowed() = 0;
    virtual void Restored(float beam) = 0;

    // Lo que se mide.
    virtual float Beam() const = 0;
    virtual float LightIntensity() const = 0;

    // True UNA vez, la primera que se pregunta despues de que el emisor se
    // asiente. Es el golpe que sacude la camara, y se consume al leerlo para
    // que dos lectores no lo cuenten dos veces - la alternativa era una senal,
    // y una senal por emisor es maquinaria para un solo aviso.
    virtual bool TakeLocked() = 0;
};

class Lasers {
public:
    static void Register(Laser* laser, LaserKind kind);
    static void Unregister(Laser* laser);

    static const std::vector<Laser*>& Lateral();
    static const std::vector<Laser*>& Diagonal();

    // Los siete, laterales primero. Es el orden de la escena y el mismo que
    // `lateral_lasers + diagonal_lasers` del original, que las dos cinematicas
    // escriben en casi todas sus lineas.
    static const std::vector<Laser*>& All();

    static int Count();

    // Todos escondidos. Lo llama la direccion al empezar una partida.
    static void AllHidden();

    // El sobrecalentamiento de los SIETE a la vez, que es como la crisis lo usa
    // siempre: el calor es del nucleo, no de un emisor. Existe para que quien
    // avisa no tenga que recorrer la lista - y sobre todo para que no tenga que
    // acordarse de recorrer TODA la lista, que es donde se cuela un emisor que se
    // queda rojo cuando los demas se enfrian.
    static void SetOverloadAll(float value);

private:
    Lasers() = delete;
};

} // namespace anomaly

#pragma once

// Chispas, fragmentos y estelas: las particulas del original
// (`CPUParticles3D` en laser_emitter.gd y singularity_hunger.gd), sin
// particulas en el motor.
//
// LA DECISION, Y LO QUE CUESTA
//
// El motor no tiene particulas (es el hueco 15, M7, y no esta pedido). Lo que el
// juego necesita de ellas es poco y siempre igual: un punto que sale disparado,
// cae o frena, y cambia de color de blanco a su tinte mientras se apaga. Y este
// juego se dibuja a 320x180: una chispa del original (un cuadrado de 2,5 cm
// mirando a la camara) es UN pixel, y un fragmento del horizonte son dos.
//
// Asi que se simulan aqui, en el mundo, y se DIBUJAN COMO UI: cada particula se
// proyecta con la misma matriz con la que se dibujo la escena y se pinta como
// un rectangulo de uno o dos pixeles de juego. Pasan por el post-proceso como
// todo lo demas (el cuantizado y el dither las tratan igual que a la escena),
// que es lo que hace que no se lean como un HUD encima.
//
// Lo que se pierde: que algo las TAPE. Una chispa detras del panel se ve igual.
// En la practica salen de los emisores y del agujero negro, que estan en el
// centro de todos los planos de la crisis, y nada se interpone; si algun dia se
// nota, la salida es preguntar por la profundidad con un rayo por rafaga (no
// por particula).
//
// Con REDUCE FLASHING (`SetCalm`) salen la mitad y mas tenues, como el `_calm()`
// del original.

#include <DirectXMath.h>

#include <cstdint>

namespace strace {
struct GameObject;
}

namespace anomaly {

class Sparks {
public:
    // Una rafaga: `amount` chispas desde `pos`, a hasta `speed` m/s en todas
    // direcciones, con gravedad. Es el `_burst` del original.
    static void Burst(const DirectX::XMFLOAT3& pos, int amount, float speed, const DirectX::XMFLOAT3& color);

    // Fragmentos que salen de una esfera de radio `radius` y se quedan
    // flotando (sin gravedad, frenando un poco): la desintegracion del
    // horizonte. Mas grandes y mucho mas largos que las chispas.
    static void Shards(const DirectX::XMFLOAT3& center, float radius, float strength, const DirectX::XMFLOAT3& color);

    // Los pedazos del escudo cuando estalla: salen de la superficie de la
    // esfera, rapido, frenando, y se apagan en dos segundos.
    static void ShieldShards(const DirectX::XMFLOAT3& center, float radius, const DirectX::XMFLOAT3& rim,
                             const DirectX::XMFLOAT3& color);

    // Una estela que sigue a `node` mientras viva el identificador. Lo que el
    // agujero negro se traga deja una mientras cae.
    static uint32_t Trail(const strace::GameObject* node, const DirectX::XMFLOAT3& color);
    static void StopTrail(uint32_t id);

    // Simula y dibuja. Una vez por frame, DESPUES de que la camara este donde
    // se va a dibujar (la sacudida incluida).
    static void Update(float deltaSeconds);

    static void SetCalm(bool calm);
    static void Clear();

    // Para las pruebas: cuantas hay vivas, y cuantas se dibujaron el ultimo
    // frame (las que quedaron detras de la camara o fuera de cuadro no).
    static int Alive();
    static int DrawnLastFrame();

private:
    Sparks() = delete;
};

} // namespace anomaly

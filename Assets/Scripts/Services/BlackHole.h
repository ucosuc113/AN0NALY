#pragma once

// El agujero negro de la fase 3. Port de
// `Proyectos godot/AN0MALY/scripts/black_hole.gd` (331 lineas) y
// `black_hole_driver.gd` (96).
//
// QUE ES ESTA PIEZA, PORQUE NO ES LO QUE PARECE
//
// No es geometria. Es UN shader -`Assets/Shaders/BlackHole.hlsl`- que hace
// raymarching dentro de una esfera envolvente y resuelve ahi dentro la lente
// gravitatoria, el horizonte, el disco de acrecion, su ruido, sus brazos y el
// doppler. La malla solo delimita el volumen del trazado.
//
// O sea que las 427 lineas de los dos archivos de Godot son, casi enteras,
// EMPUJAR PARAMETROS. Y eso es exactamente lo que este servicio hace: lleva el
// estado, lo anima, y lo escribe en los `UserParams` del material una vez por
// frame.
//
// POR QUE NO SE PUDO PORTAR HASTA AHORA
//
// Porque un script no alcanzaba el `MaterialCache`: `SceneService` daba las
// raices y las mallas, no los materiales. De una pieza cuyo unico contenido son
// veinticinco parametros animados, eso quiere decir que no se podia animar
// ninguno. `SceneService::Materials()` es lo que lo abrio, y es el mismo cambio
// que hizo que la reticula del escudo se pinte.
//
// LOS DOS MODOS, QUE SON DEL ORIGINAL
//
//   Durante el NACIMIENTO (fase 3), la cinematica lo anima a mano: aparece el
//   horizonte, tres golpes lo hacen crecer, se forma el disco, y en el DROP
//   nace. `Alive()` es false todo ese rato.
//
//   Despues, `SetAlive(true)` le pasa el control a la SIMULACION: la masa del
//   nucleo manda el tamano del horizonte, la temperatura el color, la
//   inestabilidad la turbulencia y el bamboleo. Eso es `black_hole_driver.gd`,
//   y es lo que hace que el agujero negro sea un instrumento de lectura del
//   reactor y no un adorno.
//
// LO QUE NO SE PORTA
//
// El modo `draw_over_everything` del original, que cambia el shader para que
// corte cada rayo contra la profundidad de la escena en vez de fiarse de la
// prueba de profundidad. Se enciende en el climax, cuando el agujero crece mas
// que la sala. Pide un paquete de motor que no esta aprobado (leer la
// profundidad de la escena desde un material transparente, y dibujar las caras
// de atras); hasta entonces el climax hace crecer el agujero hasta donde la
// prueba de profundidad normal lo deja ver, y el final lo cubre el destello.
// Esta anotado en `docs/02` (R6-d).

#include "Engine/Gameplay/Tween.h"

#include <DirectXMath.h>

namespace strace {
struct GameObject;
}

namespace anomaly {

class BlackHole {
public:
    // Busca el nodo y su volumen, y lo deja escondido. Lo llama la direccion al
    // empezar una partida: sin esto la segunda partida dentro del mismo Editor
    // empieza con un agujero negro ya formado.
    static void Install(strace::GameObject* owner);
    static bool Ready();

    // Una vez por frame, desde la direccion. Hace tres cosas: avanza la fase
    // del remolino, corre el conductor si esta vivo, y escribe el material.
    static void Update(float deltaSeconds);

    // Lo pone en `at` (el centro del escudo), diminuto y apagado, y lo hace
    // visible. Es el `prepare()` del original, y es lo que la fase 3 llama en
    // el segundo 39,6 cuando aparece el horizonte de sucesos.
    static void Prepare(const DirectX::XMFLOAT3& at);
    static void Hide();
    static bool Visible();

    // --- Lo que la cinematica del nacimiento mueve ------------------------
    //
    // Con `seconds` en cero se ponen de golpe, que es lo que el DROP necesita:
    // ahi el original asigna los valores directamente y despues tweenea desde
    // ellos.

    static void SphereRadiusTo(float radius, float seconds,
                               strace::Transition transition = strace::Transition::Sine,
                               strace::Easing easing = strace::Easing::InOut);
    static void DiscRadiusTo(float radius, float seconds,
                             strace::Transition transition = strace::Transition::Sine,
                             strace::Easing easing = strace::Easing::InOut);
    static void DiscOpacityTo(float opacity, float seconds);
    static void DiscBrightnessTo(float brightness, float seconds,
                                 strace::Transition transition = strace::Transition::Sine,
                                 strace::Easing easing = strace::Easing::InOut);
    static void SwirlSpeedTo(float speed, float seconds);

    // --- Lo que la crisis mueve (R6-d) -------------------------------------
    //
    // El climax, el congelamiento, el apagado y la detonacion animan casi todos
    // los parametros del shader, cada uno con su curva - en el original son
    // tres docenas de `tween_property(bh, "...", ...)`. Con un metodo por
    // parametro esto serian veinte funciones que hacen lo mismo; con un enum la
    // crisis se lee igual que el original, una linea por parametro.
    //
    // Solo tienen sentido con el conductor APAGADO (`SetAlive(false)`): con el
    // conductor encendido, el siguiente frame los vuelve a llevar a lo que dice
    // el reactor. Es lo mismo que hace el original (`driver.alive = false`
    // antes de cada final).
    enum class Param {
        SphereRadius,
        DiscRadius,
        DiscOpacity,
        DiscBrightness,
        SwirlSpeed,
        DiscInnerRatio,
        DiscFalloff,
        DiscThicknessRatio,
        Bend,
        Doppler,
        Turbulence,
        NoiseDetail,
        SpiralTightness,
        RingContrast,
        FilamentFlatten,
        FilamentWidth,
        FilamentContrast,
        TiltX,
        TiltY,
        TiltZ,
    };
    static void To(Param param, float value, float seconds,
                   strace::Transition transition = strace::Transition::Linear,
                   strace::Easing easing = strace::Easing::InOut);
    static float Value(Param param);

    // Los dos colores del disco, de golpe (seconds = 0) o fundidos. Cada canal
    // es un tween: el motor tweenea floats.
    static void ColdTo(const DirectX::XMFLOAT3& cold, float seconds);
    static void HotTo(const DirectX::XMFLOAT3& hot, float seconds);
    static DirectX::XMFLOAT3 Cold();
    static DirectX::XMFLOAT3 Hot();

    // Corta todos los tweens que la crisis lanzo sobre el agujero. Es el
    // `grow.kill()` del original: un plano nuevo de la cinematica arranca sus
    // tweens, y los del plano anterior no pueden seguir peleando por el mismo
    // parametro.
    static void KillTweens();

    // Donde esta, y hacia donde mira el disco, en el MUNDO. Las ondas
    // expansivas salen de aqui en el plano del disco, y lo que se traga cae
    // hacia aqui.
    static DirectX::XMFLOAT3 Center();
    static DirectX::XMFLOAT3 DiscNormal();

    // --- El conductor -----------------------------------------------------

    // True = manda la simulacion. La fase 3 lo enciende 1,6 s despues del DROP,
    // como el original: ese retraso es lo que deja que el destello del
    // nacimiento se vea antes de que el reactor empiece a mandar.
    static void SetAlive(bool alive);
    static bool Alive();

    // --- Lo que se mide ---------------------------------------------------

    static float SphereRadius();
    static float DiscRadius();
    static float DiscOpacity();
    static float DiscBrightness();
    static float SwirlSpeed();

    // La fase acumulada del remolino. Es lo que dice si el disco esta GIRANDO:
    // un disco con su velocidad puesta y la fase parada esta quieto, y eso no
    // se distingue mirando un solo frame.
    static float SwirlPhase();

    // True si el servicio esta escribiendo el material de verdad. Ver la misma
    // nota en `Shield.h`: con esto en false el shader no se anima solo - se
    // queda con los parametros del `.strmat`, que son un agujero negro de
    // tamano cero, o sea nada.
    static bool DrivingMaterial();

private:
    BlackHole() = delete;
};

} // namespace anomaly

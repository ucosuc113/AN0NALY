#pragma once

// Los efectos de sonido. Port de `Proyectos godot/AN0MALY/scripts/sfx.gd`.
//
//   Sfx::Play("crt_click");
//   Sfx::Play("crt_type", -3.0f, RandRange(0.95f, 1.08f));
//   VoiceId v = Sfx::Loop("siren", -23.0f);   ...   Sfx::Stop(v);
//
// Los sonidos los calcula `Synth/SfxSynth` (ningun archivo de audio); esto es
// lo que los convierte en `AudioClip` y los manda al bus Sfx del motor, que es
// el que controla el ajuste de volumen de efectos.
//
// SE CALCULAN EN OTRO HILO, Y QUIEN LLEGA ANTES ESPERA
//
// Como en el original, que generaba los de la sala en un `Thread` para no
// alargar el arranque. Aqui con mas motivo: los scripts del proyecto se
// compilan sin optimizar, y en Debug sintetizar las reverbs largas de la sala
// son segundos. Bloquear el primer frame con eso seria sumarlos a la carga.
//
// Un sonido pedido antes de estar listo NO se pierde: queda anotado y suena al
// llegar (el `await _wait_stream` del original). Pero con un tope - si tarda
// mas de `kLateLimit` se descarta avisando -: un clic que suena dos segundos
// despues de hacer clic se lee como un error del juego, no como un clic.
//
// EL TONO (`pitch`) SE CALCULA, NO SE PIDE AL MEZCLADOR
//
// El mezclador del motor no tiene velocidad de reproduccion por voz. El
// original la usa poco y siempre igual: un tono fijo por llamada, para variar
// un crujido o hacer mas grave una explosion. Remuestrear el clip a ese tono
// una vez y guardarlo da lo mismo al oido. Los tonos se redondean al 1% para
// que los crujidos al azar (`randf_range(0.7, 0.95)`) no llenen la memoria de
// copias casi iguales.
//
// LO QUE SE CORTA: el volumen de una voz que ya suena. El mezclador no lo deja
// cambiar, asi que la sirena del derretimiento, que en el original sube y baja
// con `move_toward`, aqui se enciende y se apaga a rafagas (ver CrisisDirector).

#include "Engine/Audio/AudioMixer.h"

#include <string>

namespace anomaly {

class Sfx {
public:
    // Al empezar la partida: arranca el hilo que calcula los sonidos (si no se
    // calcularon ya en una partida anterior del mismo Editor: el banco
    // sobrevive a Detener, como todo el estado de Scripts.dll, y no hay por que
    // volver a pagarlo).
    static void Install();

    // Una vez por frame: incorpora lo que el hilo termino y suena lo que estaba
    // esperando.
    static void Update();

    // Al terminar: espera al hilo y suelta las voces en bucle. Tiene que ir en
    // un OnDestroy y nunca al descargar el DLL (ver Music.h: un join dentro del
    // candado del cargador de Windows es un bloqueo mutuo).
    static void Shutdown();

    // `volumeDb` como en Godot (0 = tal cual); `pitch` 1 = tal cual, 2 = una
    // octava arriba. Un nombre que no existe avisa en el log una vez.
    static void Play(const std::string& name, float volumeDb = 0.0f, float pitch = 1.0f);

    // En bucle hasta Stop. Solo si el sonido ya esta listo: un bucle que entra
    // tarde es una sirena que empieza cuando ya no corresponde, asi que devuelve
    // 0 y quien lo pidio decide (CrisisDirector lo reintenta el frame siguiente).
    static strace::VoiceId Loop(const std::string& name, float volumeDb = 0.0f);
    static void Stop(strace::VoiceId voice);

    // Si ya se puede sonar (para las pruebas y para Loop).
    static bool Ready(const std::string& name);
    static bool AllReady();

    // Un numero al azar en [lo, hi), para las variaciones de tono que el
    // original pide con `randf_range` en cada llamada. Propio y sembrado, como
    // todo el azar del juego: una corrida se puede repetir.
    static float Rand(float lo, float hi);

    // Cuantos se sonaron y cuantos se descartaron por llegar tarde o no
    // existir, desde Install. Para las pruebas: "el clic sono" no se puede
    // oir desde un .cpp, pero si contar.
    static int PlayedCount();
    static int DroppedCount();
    static const std::string& LastPlayed();

private:
    Sfx() = delete;
};

} // namespace anomaly

#pragma once

// La musica de la partida. Port de
// `Proyectos godot/AN0MALY/scripts/game_music.gd`.
//
//   StartBackground()   al quedar la sala a la vista: entra con fundido, baja
//                       y en bucle
//   PlayTrack(ruta)     la musica de una fase: el fondo se va y vuelve solo
//                       cuando la pista termina
//   Duck(db, t)         baja la pista sin pararla (al terminar una cinematica)
//   TrackTime()         el segundo EXACTO de la pista de fase, para sincronizar
//
// EL MOTOR TIENE UN SOLO HUECO DE PISTA, Y ESO DECIDE TODO LO DEMAS
//
// En Godot esto eran dos `AudioStreamPlayer`: uno para el fondo y otro para la
// pista de fase, y `play_track` los solapaba 1,8 s. Aqui no se puede, y no es
// una carencia: `AudioService` dice explicitamente que solo hay UNA pista
// porque es la que marca el reloj, y dos a la vez harian ambigua la pregunta
// "en que segundo va" - que es justo la pregunta de la que cuelgan las
// cinematicas.
//
// Asi que el fondo y la pista se turnan el mismo hueco, y el solape se
// convierte en un relevo: el fondo se desvanece, se para, y entra la pista. Se
// pierde el cruce de 1,8 s; no se pierde nada de lo que la musica hace por el
// juego. Y como solo suena una cosa a la vez, TODOS los fundidos pueden ser del
// BUS - que es el idioma del motor ("los fundidos son TweenTo sobre el volumen
// del bus") - dejando el volumen de cada voz para lo que de verdad es: su
// nivel de mezcla.
//
// POR QUE `TrackTime()` NO ES `AudioService::TrackTime()`
//
// Es la misma trampa que `game_music.gd` documenta, por el otro lado. Alli
// `track_time()` devuelve -1 si no hay pista de FASE, aunque el fondo este
// sonando. Aqui hace falta lo mismo y con mas motivo: como el fondo ocupa el
// hueco de la pista, `AudioService::TrackTime()` contesta el segundo DEL FONDO
// cuando no hay fase, y una cinematica que espere hasta el segundo 10 se
// cumpliria con el fondo, en el momento equivocado y sin un solo error.
//
// De ahi que `co_await WaitTrackTime(t)` solo tenga sentido DESPUES de
// `PlayTrack`: el reloj del motor sigue al hueco, no a la intencion. Quien
// quiera saber si hay musica de fase que pregunte aqui.

#include "Engine/Gameplay/Coroutine.h"

namespace strace {
struct GameObject;
}

#include <string>

namespace anomaly {

class Music {
public:
    // Abre el fondo por adelantado y lo deja listo. Abrir cuesta -se
    // decodifica un cuarto de segundo por delante- y hay un momento en que
    // conviene pagarlo: al cargar la escena, no al empezar la cinematica.
    //
    // `owner` es el nodo del que cuelgan los fundidos. El motor insiste en que
    // una corrutina lleve dueno -es lo que hace que muera con el objeto en vez
    // de seguir escribiendo- y un servicio sin nodo propio tiene que pedirlo
    // prestado. El de la direccion es el correcto: la musica vive tanto como
    // la partida.
    static void Install(strace::GameObject* owner);

    // --- Prestar el audio a otro -----------------------------------------
    //
    // Mientras hay una retencion, la musica NO suena: las peticiones se anotan
    // y se atienden al soltarla.
    //
    // Existe por la suite. `AudioCheck` necesita el dispositivo entero para lo
    // suyo -empieza afirmando que no hay ninguna pista sonando- y el motor
    // tiene un solo hueco de pista, asi que con la musica de fondo puesta esa
    // afirmacion es falsa. Hoy se cumple por el ORDEN en que el nodo raiz lista
    // sus scripts, que es una forma elegante de decir "por casualidad":
    // reordenarlos la rompe, y el fallo diria "no hay dispositivo" en vez de
    // "dos cosas quieren el mismo hueco".
    //
    // Que lo pida la prueba y no que la musica lo adivine: el juego no tiene
    // por que saber que existe una suite, y la suite si sabe que esta pidiendo
    // prestado algo que no es suyo.
    static void Hold();
    static void Release();
    static bool Held();

    // Una vez por frame, desde la direccion. Es donde el fondo vuelve cuando
    // puede: al soltarse una retencion, o si algo se llevo la pista por
    // delante.
    //
    // Aqui y no dentro de `Release()` porque soltar puede pasar en cualquier
    // parte -incluso en el OnDestroy de quien tenia prestado el audio, con la
    // escena desmontandose- y arrancar una corrutina ahi revienta. Este Update
    // solo corre mientras hay partida, que es justo cuando tiene sentido.
    static void Update();

    // Todo callado y sin pista. Lo llama la direccion al empezar una partida.
    static void Reset();

    // SUELTA EL STREAM DE FONDO, Y ESTO NO ES PROLIJIDAD: ES LO QUE EVITA QUE
    // EL EDITOR SE CUELGUE AL CERRAR.
    //
    // `AudioStream` lleva su propio hilo decodificador, y su destructor hace
    // `join`. El motor eligio un hilo POR STREAM justo para no tener que parar
    // nada global al descargar el DLL, y lo dice con todas las letras en
    // `Engine/Audio/AudioStream.h`: hacer ese join dentro del candado del
    // cargador de Windows es "un bloqueo mutuo esperando a pasar".
    //
    // Y este servicio lo reintroducia: el stream de fondo vive en un ESTADO
    // ESTATICO de `Scripts.dll`. Al descargar el DLL, ese estatico se destruye
    // dentro del candado del cargador, suelta la ultima referencia al stream, y
    // el join se hace exactamente donde no se puede. El sintoma es un
    // `Editor.exe` que termina sus comprobaciones, no escribe "Editor cerrado",
    // se queda con `Scripts.dll` tomado y tarda entre 40 segundos y 40 minutos
    // en morirse - o sea que no se puede recompilar hasta entonces.
    //
    // No da error en ningun sitio y no se parece a un problema de audio, que es
    // lo que lo hizo costar tanto: parece que el Editor "tarda en cerrar".
    //
    // La solucion es soltarlo ANTES, desde el hilo del juego: la direccion lo
    // llama en su `OnDestroy`, que corre en `scriptInstances.Stop()` - o sea una
    // linea antes del `scriptHost.Unload()` que descarga el DLL. Ahi el join es
    // un join normal y tarda lo que tarda un hilo en salir de un `sleep`.
    static void Shutdown();

    // El fondo, con su fundido de entrada. Se espera.
    static strace::Co StartBackground();

    // Lo desvanece (un final). Vuelve con StartBackground().
    static strace::Co StopBackground(float seconds = 2.0f);

    // La musica de una fase, por ruta relativa a la carpeta del proyecto. El
    // fondo se va antes y vuelve solo cuando esta termina.
    // La ruta va POR VALOR, y no es descuido: es una corrutina que puede
    // esperar (el fondo se funde antes de que entre la pista), y una
    // referencia a la cadena temporal de quien llama apuntaria a nada cuando
    // la corrutina se despierte. Paso con la pista del derretimiento, pedida
    // desde un `const wchar_t*`: la ruta llego vacia al motor.
    static strace::Co PlayTrack(std::wstring relativePath, float volumeDb = -6.0f);

    static strace::Co StopTrack(float seconds = 1.5f);

    // Poner YA una copia recortada de una pista, que empieza en el segundo
    // `fromSeconds` de la original: `TrackTime()` sigue contestando en tiempos
    // de la original. Es el `seek_track` de Godot sin que el motor sepa saltar
    // (las copias salen de ffmpeg, ver Assets/Audio/KineticEnergy_*.ogg).
    //
    // No es corrutina: quien salta espera tiempos de pista en la linea
    // siguiente, y con la pista todavia sin poner esas esperas se darian por
    // cumplidas y la cinematica entera pasaria de golpe.
    static void Jump(const std::wstring& relativePath, double fromSeconds, float volumeDb = -6.0f);

    // Lo mismo hacia un segundo cualquiera, para el "adelantar" de desarrollo:
    // decodifica el resto de la pista a memoria, que cuesta un tiron y por eso
    // no es lo que usa el juego.
    static void SkipDecoded(const std::wstring& relativePath, double toSeconds, float volumeDb = -6.0f);

    // Baja la pista sin pararla, y la deja ahi.
    static strace::Co Duck(float volumeDb, float seconds);

    // Hay una pista de FASE en curso. No dice si se esta oyendo: dice si la hay,
    // que es lo que una cinematica necesita saber para no darse por terminada
    // durante una pausa.
    static bool TrackLive();

    // El segundo de la pista de fase, o -1 si no hay (ver la cabecera).
    static double TrackTime();

    // SALTAR LA PISTA, SIN PODER SALTARLA.
    //
    // El original salta la pista del derretimiento dos veces: al acto II
    // cuando la purga no alcanzo (`seek_track(ACT_II)`), y a ocho segundos del
    // punto de no retorno cuando el apagado llega tarde (`seek_track(DET_START)`).
    // Las dos cinematicas que siguen estan escritas contra tiempos de pista.
    //
    // El motor no deja reposicionar una pista que ya suena (el paquete E2 no se
    // aprobo), asi que lo que se mueve es el RELOJ: desde aqui `TrackTime()`
    // contesta la pista mas `seconds`. La cinematica cae donde tiene que caer;
    // lo que se oye sigue siendo el tramo de la cancion que ya sonaba. Para que
    // por lo menos el pulso no se descuadre, quien lo pide redondea el salto a
    // compases enteros (ver CrisisDirector).
    //
    // Se pone a cero con cada pista nueva.
    static void ShiftTrackClock(double seconds);
    // El nivel de la musica PUESTA (el ajuste de volumen del jugador). Ver Settings.h.
    static void SetLevelDb(float db);
    static float LevelDb();
    static double TrackClockShift();

    static bool BackgroundPlaying();

private:
    Music() = delete;
};

} // namespace anomaly

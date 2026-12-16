#pragma once

// El reloj de una cinematica: "esperar hasta el segundo 10,68 de la pista".
//
// Las dos cinematicas grandes de AN0MALY (fases 2 y 3) estan escritas contra
// tiempos ABSOLUTOS de su cancion - 42 `_at(t)` y 20 `_cut(vista, t)` entre las
// dos - y eso no es un detalle de implementacion: los cortes caen en los bombos
// y los subtitulos en los compases. Acumular esperas relativas aguanta un
// minuto y se desfasa a los cinco, que es justo el largo de estas dos.
//
// POR QUE NO ES `WaitTrackTime` A SECAS
//
// Por dos razones, y las dos ya estan documentadas en otro sitio:
//
// 1. `WaitTrackTime` pregunta por el reloj DEL MOTOR, que contesta por lo que
//    este sonando. Con la musica de fondo puesta y sin pista de fase, el motor
//    tiene un segundo 10 perfectamente valido y la cinematica entera se
//    ejecutaria contra la cancion equivocada, sin un solo error. Ver
//    `Services/Music.h`: el juego pregunta por `Music::TrackTime()`, que
//    devuelve -1 mientras no haya fase.
//
// 2. Si la pista NO se puede poner - el archivo no esta, o el decodificador se
//    rindio - `WaitTrackTime` no se cumple NUNCA. Eso es correcto para el
//    motor (quedarse quieto es un sintoma que se ve) y es la respuesta
//    equivocada aqui: dejaria la fase 2 colgada a mitad, con las franjas
//    puestas y el panel esperando un `CompletePhase` que no llega, o sea una
//    partida rota por un mp3 que falta.
//
// Asi que este reloj tiene dos fuentes y elige en cada espera:
//
//   con pista de fase   el segundo de la pista (lo que el jugador OYE, con la
//                       latencia de salida ya descontada)
//   sin pista           un cronometro, y los mismos tiempos absolutos
//                       convertidos en las esperas RELATIVAS que los separan
//
// La segunda no es un modo degradado escondido: la cinematica se ve entera y en
// su ritmo, solo que en silencio. Y si la pista se corta a mitad, las esperas
// que queden siguen por el cronometro desde donde iba - que es lo que hace que
// una cancion que termina antes de tiempo no adelante los ultimos cortes de
// golpe.

#include "../Services/Music.h"

#include "Engine/Gameplay/Coroutine.h"

namespace anomaly {

class PhaseClock {
public:
    // El cero. Se llama justo despues de pedir la pista.
    void Start() { m_mark = 0.0; }

    // Espera hasta el segundo `seconds` de la cinematica.
    strace::Co At(double seconds) {
        // La consola de desarrollo se saltea las cinematicas: cada espera se
        // cumple en el acto y la secuencia corre hasta el final, con el ESTADO
        // final correcto aunque los tweens arranquen todos juntos. Es lo que
        // `dev_shortcuts.gd` conseguia parando la pista.
        if (Skipping()) {
            m_mark = seconds;
            co_return;
        }
        if (Music::TrackLive()) {
            // La segunda mitad de la condicion es lo que impide que esto se
            // cuelgue: si la pista se para o termina, la espera se cumple y las
            // siguientes pasan al cronometro.
            co_await strace::WaitUntil(
                [seconds] { return !Music::TrackLive() || Music::TrackTime() >= seconds; });
            m_mark = seconds;
            co_return;
        }

        // El cronometro. Se espera la DIFERENCIA con el hito anterior, que es
        // como un tiempo absoluto se convierte en uno relativo sin perder el
        // origen: los hitos siguen siendo los del guion.
        const double wait = seconds - m_mark;
        m_mark = seconds;
        if (wait > 0.0) co_await strace::WaitSeconds(static_cast<float>(wait));
    }

    // El segundo en el que la cinematica cree estar. Para el log y las
    // comprobaciones; la secuencia no lo necesita.
    double Mark() const { return m_mark; }

    // Contra que se esta sincronizando ahora mismo.
    static bool OnTrack() { return Music::TrackLive(); }

    static bool& Skipping() {
        static bool skip = false;
        return skip;
    }

private:
    // El ultimo hito alcanzado. Con pista es informativo; sin ella es el origen
    // desde el que se miden las esperas.
    double m_mark = 0.0;
};

} // namespace anomaly

#pragma once

// Los efectos de sonido de AN0MALY, sintetizados. Port de
// `Proyectos godot/AN0MALY/scripts/sfx_synth.gd`.
//
// EL JUEGO NO TIENE UN SOLO ARCHIVO DE SONIDO. Cada efecto - el clic del CRT,
// el golpe de las luces, la sirena, la explosion final - se CALCULA una vez al
// arrancar, con semillas fijas, como PCM mono a 44100 Hz. Eso era una decision
// del original (40 KB de GDScript en vez de un repositorio lleno de .wav) y se
// conserva tal cual: el motor ya sabe sonar un bloque de muestras que alguien
// acaba de calcular (`MakeClipFromPcm16`), que es justamente para lo que se
// penso `AudioClip`.
//
// POR QUE ESTO NO INCLUYE EL MOTOR
//
// Es matematica de muestras y nada mas: devuelve `std::vector<float>`. Asi se
// puede comprobar sin dispositivo (que no haya NaN, que el pico sea el pedido,
// que el bucle de la sirena empalme) y el dia que el juego tenga un binario de
// pruebas propio, se muda tal cual. Quien lo convierte en sonido es
// `Services/Sfx`, que es la unica parte que toca `AudioService`.
//
// Va en su propia carpeta (`Synth/`) y no en `Core/` porque no es dominio: no
// decide nada del juego. Comparte con `Core/` la regla que importa - sin motor -
// y nada mas.
//
// LAS FAMILIAS, como en el original:
//   crt_*     terminal vieja: ondas casi cuadradas, clics de rele, estatica.
//   menu_*    menu flotando en la oscuridad: senos suaves con eco.
//   lights_*  la sala: golpes industriales grandes con reverb de nave.
//
// Las semillas son las del original (7157 y 9203), pero el generador no es el
// PCG de Godot bit a bit, asi que el ruido no sale identico muestra a muestra.
// No importa: lo que el oido reconoce de estos sonidos es la forma - las
// envolventes, los barridos, la reverb - y eso se porto linea por linea.

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace anomaly::synth {

constexpr int kSampleRate = 44100;

// Un sonido terminado: muestras en [-1, 1] ya normalizadas a su pico.
struct Sound {
    std::vector<float> samples;
    // En bucle (la sirena, los zumbidos): sin fundidos en los bordes, y
    // pensados para que la ultima muestra empalme con la primera.
    bool loop = false;
};

// Un sonido puede tener VARIANTES (las teclas del CRT: cinco, y se elige una al
// azar en cada pulsacion para que no suene a metralleta).
using Bank = std::map<std::string, std::vector<Sound>>;

// Los del CRT y el menu: cortos, se generan primero porque se usan enseguida.
Bank BuildUi();

// Los de la sala: reverb larga, son la mayor parte del calculo.
Bank BuildRoom();

// Los nombres que cada grupo produce, sin calcular nada. Para que quien pide un
// sonido antes de que este listo pueda distinguir "todavia no" de "no existe".
const std::vector<std::string>& UiNames();
const std::vector<std::string>& RoomNames();

// Cambia la velocidad de reproduccion (el `pitch_scale` de Godot): 2 = una
// octava arriba y la mitad de largo. Interpolacion lineal, que para efectos
// de este tipo - ruido filtrado y tonos graves - no se distingue de una mejor.
std::vector<float> Resample(const std::vector<float>& in, float pitch);

} // namespace anomaly::synth

#pragma once

// Los avisos de crisis en pantalla. Port de
// `Proyectos godot/AN0MALY/scripts/alert_overlay.gd`.
//
// Es un PRESENTADOR y nada mas: no mira el reactor, no decide nada y no tiene
// reloj propio mas que el del parpadeo. Quien decide es `Core/CrisisWatch`, y
// quien traduce su informe a estas llamadas es la direccion. Asi el aviso se
// puede probar mirandolo y la decision se puede probar sin mirar nada.
//
//   ShowAlert(t)        borde rojo que late + cartel con el triangulo
//   ShowNotice(t, c)    cartel sin borde rojo (CRYO LOCK en cian, por ejemplo)
//   SetDetail(t)        segunda linea: la cuenta, el porcentaje
//   SetHint(t)          tercera linea, mas apagada: QUE hacer para salir
//   SetProgress(v)      barra bajo el cartel (negativo = sin barra)
//   Clear()
//
// `ShowAlert` y `ShowNotice` se pueden llamar todos los frames: si el cartel no
// cambio no hacen nada. Sin eso, cada frame reiniciaria el fundido del borde y
// el latido se quedaria congelado en su primer instante.
//
// MODO COMPACTO, que es lo que lo hace usable
//
// El derretimiento dura tres minutos, y un cartelon en el medio de la pantalla
// todo ese rato tapa justo lo que hay que mirar. En compacto el aviso se encoge
// a una franja fina arriba a la izquierda - un punto que late, el reloj y la
// pista en gris - y `FlashBanner` saca el cuadro grande unos segundos para los
// cambios de acto. El banner tiene PRIORIDAD: mientras dura, ni `ShowAlert` ni
// `SetDetail` pueden pisarlo aunque los llamen todos los frames.
//
// EL TRIANGULO SE DIBUJA, NO SE ESCRIBE
//
// El original pone "⚠ TEXTO ⚠". `PixelFont` son 95 glifos ASCII, asi que ese
// caracter no existe y escribirlo saldria como basura o como nada. Se dibuja con
// rectangulos, que es exactamente como la fuente dibuja los suyos (ver
// `PixelFont.cpp`: un glifo son las corridas de pixeles encendidos). Poner un
// "!" en su lugar habria sido mas corto y se habria leido como otra cosa.

#include "Engine/UI/UiDrawList.h"

#include <string>
#include <string_view>

namespace anomaly {

class AlertOverlay {
public:
    // Deja el aviso como al empezar una partida. Hace falta por lo de siempre:
    // el estado de un `Scripts.dll` sobrevive a Detener, asi que sin esto la
    // segunda partida dentro del mismo Editor empieza con el cartel de la
    // primera puesto.
    static void Reset();

    static void ShowAlert(std::string_view text, float period = 0.667f);
    static void ShowNotice(std::string_view text, const strace::UiColor& color);
    static void SetDetail(std::string_view text);
    static void SetHint(std::string_view text);
    static void SetClock(std::string_view text);
    static void SetProgress(float value);
    static void Clear();

    static void SetCompact(bool value);
    static bool Compact();

    static void FlashBanner(std::string_view text, float seconds = 2.5f);
    static bool BannerActive();

    // Si el aviso se dibuja o no. La direccion lo apaga en las vistas de monitor,
    // donde estorba.
    static void SetVisible(bool value);
    static bool Visible();

    // Una vez por frame, desde el HUD. Dibuja y avanza el latido.
    static void Draw(strace::UiDrawList& ui, float deltaSeconds);

    // Lo que hay puesto, para las pruebas.
    static const std::string& Title();
    static const std::string& Detail();
    static const std::string& Hint();
    static bool IsAlert();
    static float Progress();
    static float Vignette();

private:
    AlertOverlay() = delete;
};

} // namespace anomaly

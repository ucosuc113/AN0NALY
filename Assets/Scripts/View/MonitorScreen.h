#pragma once

// La base de las pantallas de telemetria. Port de
// `Proyectos godot/AN0MALY/scripts/monitor_screen.gd`.
//
//   OFF   negro
//   BOOT  arranque: nombre del monitor, enlace con puntos y "OK"
//   LIVE  el contenido de cada monitor (DrawLive, en los hijos)
//
// Estilo: fondo negro, paneles con marco lila, titulos chicos, valores en
// blanco; los paneles sin datos muestran NO SIGNAL sobre ruido.
//
// CADA MONITOR ES UN SCRIPT ATADO A SU MALLA. Hereda de esto, dice como se
// llama y de que tamano es, y rellena `DrawLive`. La base se encarga de crear
// la pantalla (Engine/UI/Screens.h), colgarla del cristal de esa malla y correr
// la maquina de estados.
//
// LOS 15 CUADROS POR SEGUNDO, QUE NO SE PORTAN COMO EN GODOT
//
// El original se redibuja 15 veces por segundo y el SubViewport conserva lo
// ultimo dibujado entremedio. No es un ahorro: a 60 el ruido del NO SIGNAL
// hierve y deja de parecer una pantalla de equipo.
//
// Aqui la lista de dibujo se vacia CADA frame, asi que saltarse el dibujado
// dejaria la pantalla en negro. Lo que se hace en cambio es congelar el RELOJ
// que ven las animaciones: `AnimTime()` avanza a saltos de 1/15 s. Se redibuja
// siempre, pero lo que parpadea parpadea a 15, que es lo que se ve.

#include "../Services/GameWorld.h"
#include "../Services/Monitors.h"

#include "Engine/Scripting/IScript.h"
#include "Engine/UI/Screens.h"
#include "Engine/UI/UiDrawList.h"

#include <algorithm>
#include <string>

namespace anomaly {

// Un rectangulo en pixeles de la pantalla, con esquinas enteras. Es el Rect2i
// del original: en una interfaz de pixeles, medio pixel no existe.
struct ScreenRect {
    int x = 0, y = 0, w = 0, h = 0;

    int Right() const { return x + w; }
    int Bottom() const { return y + h; }
};

class MonitorScreen : public strace::IScript, public Powerable, public Interactable {
public:
    enum class State { Off, Boot, Live };

    void OnStart() override;
    void OnUpdate(float deltaTime) override;
    void OnDestroy() override;

    // Los tres monitores de la sala son puntos de mira: desde "Room" un clic
    // lleva la camara frente al cristal (interactive_monitor.gd). La vista se
    // llama como el monitor.
    bool InteractEnabled() const override;
    void OnClicked(const strace::RaycastHit& hit) override;
    // Los de la sala de emergencia se enfocan por su MonitorFocus, no asi.
    virtual bool IsMain() const { return true; }

    void PowerOn() override;
    void PowerOff() override;

    // El nucleo paso el punto de no retorno: esta pantalla ya no tiene datos.
    void Fail() override {
        m_failed = true;
        Glitch(1.0f);
    }
    void Glitch(float amount) override { m_glitch = std::max(m_glitch, amount); }
    bool Failed() const { return m_failed; }

    State CurrentState() const { return m_state; }
    strace::ScreenId Screen() const { return m_screen; }

protected:
    // --- Lo que define cada monitor ---------------------------------------

    virtual const char* ScreenName() const = 0;
    virtual const char* BootTitle() const = 0;
    virtual int Width() const = 0;
    virtual int Height() const = 0;
    virtual void DrawLive(strace::UiDrawList& ui) = 0;

    // La submalla que es el cristal. Por defecto, la de los monitores de la sala
    // (`ScreenQuadSubmesh`: Material.022 o el unico quad). Los de la sala de
    // emergencia la cambian: su pantalla es Material.028 y son dieciseis
    // triangulos, asi que reconocerla por la forma no la encuentra.
    virtual int ScreenSubmesh() const;

    // --- La paleta, la del original --------------------------------------

    static const strace::UiColor kBg, kFrame, kTitle, kValue, kDim, kAccent, kWarn, kOk;
    static const strace::UiColor kLateral, kDiagonal, kHot, kCool;

    // --- Ayudas de dibujo, con los mismos nombres que en Godot ------------

    void Text(strace::UiDrawList& ui, const std::string& text, int x, int y, const strace::UiColor& color,
              int scale = 1) const;
    int TextWidth(const std::string& text, int scale = 1) const;
    void TextCentered(strace::UiDrawList& ui, const std::string& text, int y, const strace::UiColor& color,
                      int scale = 1) const;
    void TextRight(strace::UiDrawList& ui, const std::string& text, int right, int y,
                   const strace::UiColor& color, int scale = 1) const;

    void Frame(strace::UiDrawList& ui, const ScreenRect& r, const strace::UiColor& color) const;

    // Panel con marco y titulo. Devuelve el area interior. El color es el del
    // MARCO; el titulo va siempre en kTitle, como en el original - un tablero en
    // alarma se tine el borde, no se vuelve ilegible.
    ScreenRect PanelBox(strace::UiDrawList& ui, const ScreenRect& r, const std::string& title) const;
    ScreenRect PanelBox(strace::UiDrawList& ui, const ScreenRect& r, const std::string& title,
                        const strace::UiColor& frameColor) const;

    // El "⚠ TEXTO ⚠" del original, centrado. `PixelFont` son 95 glifos ASCII y
    // ese caracter no esta, asi que el triangulo se DIBUJA con rectangulos -
    // que es como la fuente dibuja los suyos - igual que hace el cartel de
    // `AlertOverlay`. Un "!" habria sido mas corto y se lee como otra cosa.
    void WarningCentered(strace::UiDrawList& ui, const std::string& text, int y,
                         const strace::UiColor& color) const;

    // Fila "ETIQUETA ....... valor" dentro de un ancho.
    void Row(strace::UiDrawList& ui, const std::string& label, const std::string& value, int x, int y,
             int width) const;
    void Row(strace::UiDrawList& ui, const std::string& label, const std::string& value, int x, int y,
             int width, const strace::UiColor& color) const;

    // Una circunferencia, como poligono. La UI no tiene primitiva de circulo y
    // no hace falta que la tenga: a estos radios (7 a 17 pixeles) un circulo
    // son dieciseis segmentos y nadie distingue el poligono.
    void Circle(strace::UiDrawList& ui, float cx, float cy, float radius,
                const strace::UiColor& color) const;

    void Line(strace::UiDrawList& ui, float x0, float y0, float x1, float y1,
              const strace::UiColor& color) const;

    // Una elipse, como poligono. Hace falta aparte de `Circle` y no como un
    // caso suyo porque el esquema del monitor central dibuja circunferencias
    // vistas EN PERSPECTIVA - el escudo de frente y el disco de acrecion casi
    // de canto (radio vertical 0,28 del horizontal). Un circulo achatado a mano
    // por el llamante tendria que saber cuantos segmentos hacen falta, y a 24
    // pixeles de radio horizontal y 7 de vertical no son los mismos que a 36 y
    // 24.
    void Ellipse(strace::UiDrawList& ui, float cx, float cy, float rx, float ry,
                 const strace::UiColor& color) const;

    // La misma elipse en puntos sueltos. Es el hueco del escudo cuando todavia
    // no existe: un contorno punteado dice "aqui va algo" donde uno lleno diria
    // "aqui hay algo".
    void EllipseDashed(strace::UiDrawList& ui, float cx, float cy, float rx, float ry,
                       const strace::UiColor& color) const;

    // --- Las mezclas de color de Godot -----------------------------------
    //
    // `Color.darkened` / `lightened` / `lerp`, que el original usa a cada paso
    // para el parpadeo de un aviso o para tenir el escudo segun su integridad.
    // `UiColor` no las trae y no tiene por que traerlas - son de la paleta de un
    // juego, no del motor - pero escribirlas a mano en cada monitor ya empezaba
    // a repetirse.
    static strace::UiColor Darkened(const strace::UiColor& c, float amount) {
        const float k = 1.0f - amount;
        return strace::UiColor{c.r * k, c.g * k, c.b * k, c.a};
    }
    static strace::UiColor Lightened(const strace::UiColor& c, float amount) {
        return strace::UiColor{c.r + (1.0f - c.r) * amount, c.g + (1.0f - c.g) * amount,
                               c.b + (1.0f - c.b) * amount, c.a};
    }
    static strace::UiColor Mix(const strace::UiColor& a, const strace::UiColor& b, float t) {
        return strace::UiColor{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                               a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
    }

    // Panel sin datos: NO SIGNAL que parpadea sobre ruido.
    void NoSignal(strace::UiDrawList& ui, const ScreenRect& r) const;

    // Numero corto con sufijo (K, M, G, T): un decimal por debajo de 100
    // ("64.6K"), ninguno por encima ("764K"). Es lo que hace que un numero de
    // siete cifras quepa en un panel de cuarenta pixeles.
    static std::string Short(float value);

    // Un entero con formato, sin arrastrar <sstream> a cada monitor.
    static std::string Int(float value);
    static std::string Percent(float value);

    // El reloj de las animaciones, a saltos de 1/15 s (ver la cabecera).
    float AnimTime() const;

    float m_time = 0.0f;
    bool m_failed = false;
    float m_glitch = 0.0f;
    void DrawError(strace::UiDrawList& ui);
    void DrawGlitch(strace::UiDrawList& ui);

private:
    void DrawBoot(strace::UiDrawList& ui);

    void RegisterMainView();

    bool m_mainViewPending = false;
    strace::ScreenId m_screen = strace::kNoScreen;
    // El cristal dentro de la malla. Se guarda de OnStart porque el monitor
    // vuelve a reclamarlo al encenderse (ver PowerOn).
    int m_submesh = -1;
    State m_state = State::Off;
    float m_bootT = 0.0f;
};

} // namespace anomaly

// El monitor central (240x146): el estado del reactor. Port de
// `Proyectos godot/AN0MALY/scripts/monitor_central.gd`.
//
//   encabezado   el estado general, con los avisos parpadeando
//   STRUCTURE    el esquema de la camara visto de frente: los 3 lasers
//                laterales (azul), los 4 diagonales (morado), el escudo
//                (fase 2) y la singularidad con su disco (fase 3), con las
//                barras de potencia a los lados
//   ACC. DISC / SHIELD / LASERS    la columna del medio
//   CORE / OUTPUT / SEQUENCE       la columna derecha
//
// Lo que todavia no existe muestra NO SIGNAL. No es un hueco de la migracion:
// es lo que el original hace, y es la mitad de para que sirve esta pantalla -
// al empezar la partida esta casi entera en NO SIGNAL, y se va llenando fase a
// fase. Verla llenarse ES el progreso.
//
// POR QUE ESTA PANTALLA ES LA ULTIMA DE R2 Y NO LA PRIMERA
//
// Es la unica que no se puede dibujar leyendo solo la simulacion: su esquema
// lee el estado de los SIETE emisores de laser, uno por uno, y los emisores no
// existian hasta que R4 porto la secuencia de la fase 1. Portada antes, este
// panel habria sido un NO SIGNAL permanente con el codigo del esquema sin
// correr nunca - o sea sin poder saber si estaba bien.
//
// EL ORDEN DE LOS EMISORES ES EL DE LA ESCENA, Y ES PARTE DEL DIBUJO
//
// `Lasers::Lateral()[0]` es el del fondo y se dibuja visto DE PUNTA (un
// cuadrado con un punto), los otros dos son los de las paredes y se dibujan de
// perfil (una barra que apunta al centro). O sea que el indice no es un detalle
// del registro: es cual de los tres se esta mirando. Por eso `Lasers` devuelve
// vectores en el orden en que los emisores se registran, que es el de la
// escena.

#include "../Services/Lasers.h"
#include "MonitorScreen.h"

#include "Engine/Scripting/ScriptRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace strace;
using namespace anomaly;

namespace {

constexpr float kTau = 6.28318530717958647692f;

// El centro del esquema, en coordenadas del panel STRUCTURE.
struct Point {
    float x = 0.0f, y = 0.0f;
};

std::string Fixed(float value, int decimals, const char* suffix = "") {
    char buffer[48];
    std::snprintf(buffer, sizeof(buffer), "%.*f%s", decimals, static_cast<double>(value), suffix);
    return buffer;
}

} // namespace

class MonitorCentral : public MonitorScreen {
protected:
    const char* ScreenName() const override { return "MonitorCentral"; }
    const char* BootTitle() const override { return "REACTOR STATUS"; }
    int Width() const override { return 240; }
    int Height() const override { return 146; }

    void DrawLive(UiDrawList& ui) override {
        const ReactorSim& sim = GameWorld::Sim();
        DrawHeader(ui, sim);
        DrawStructure(ui, ScreenRect{0, 14, 104, 132}, sim);
        DrawMiddle(ui, 106, sim);
        DrawRight(ui, 174, sim);
    }

private:
    // --- El encabezado ----------------------------------------------------

    void DrawHeader(UiDrawList& ui, const ReactorSim& sim) {
        const ScreenRect r{0, 0, Width(), 13};
        const int alarm = sim.Alarm();
        const float t = AnimTime();

        UiColor color = kTitle;
        std::string text = ReactorStatusName(sim.Status());

        // La cuenta atras del derretimiento va pegada al estado y no en un
        // panel propio: cuando aparece, es lo unico que importa de la pantalla.
        if (sim.meltdownEta >= 0.0f) {
            const int eta = static_cast<int>(std::ceil(sim.meltdownEta));
            char buffer[32];
            std::snprintf(buffer, sizeof(buffer), " T-%02d:%02d", eta / 60, eta % 60);
            text += buffer;
        }

        if (alarm > 0) {
            // Alarma 2 no parpadea: queda fija en rojo. Un parpadeo dice
            // "atendeme"; cuando ya no hay nada que atender, apagarse medio
            // segundo de cada ocho seria decir que a veces no pasa nada.
            color = (alarm == 2 || std::fmod(t, 0.8f) < 0.55f) ? kWarn : Darkened(kWarn, 0.5f);
            text = "! " + text + " !";
        } else if (sim.stabilizing > 0.0f || sim.frozen > 0.0f) {
            color = std::fmod(t, 0.8f) < 0.55f ? kCool : Darkened(kCool, 0.4f);
        } else if (sim.shieldForming || sim.singularityForming) {
            color = std::fmod(t, 0.8f) < 0.55f ? kCool : Darkened(kCool, 0.4f);
        } else if (sim.lasersOnline) {
            color = kOk;
        }

        Frame(ui, r, alarm > 0 ? color : kFrame);
        TextCentered(ui, text, 3, color);
    }

    // --- El esquema de la camara ------------------------------------------

    void DrawStructure(UiDrawList& ui, const ScreenRect& r, const ReactorSim& sim) {
        const ScreenRect in = PanelBox(ui, r, "STRUCTURE");
        // El centro va 4 pixeles por debajo del medio: arriba tiene que caber
        // el laser del fondo visto de punta, y abajo no hay nada.
        const Point c{static_cast<float>(in.x + in.w / 2), static_cast<float>(in.y + in.h / 2 + 4)};
        const float t = AnimTime();

        PowerBar(ui, ScreenRect{in.x, in.y + 14, 4, in.h - 16}, sim.latPower / 900.0f, kLateral);
        PowerBar(ui, ScreenRect{in.Right() - 4, in.y + 14, 4, in.h - 16}, sim.diaPower / 700.0f,
                 kDiagonal);

        // El escudo (fase 2). Su opacidad es la DENSIDAD y su color la
        // INTEGRIDAD: asi las dos cifras que el panel del medio da en numeros
        // se ven aqui sin leer nada.
        if (sim.shieldOnline) {
            const float density = sim.shieldDensity / 100.0f;
            UiColor sc = Mix(kCool, kWarn, 1.0f - sim.shieldIntegrity / 100.0f);
            sc.a = 0.35f + 0.65f * density * (0.85f + 0.15f * std::sin(t * 4.0f));
            Ellipse(ui, c.x, c.y, 36.0f, 24.0f, sc);
            // Un segundo contorno un pixel adentro cuando esta denso: es lo que
            // hace que se lea como una pared y no como una linea.
            if (density > 0.6f) Ellipse(ui, c.x, c.y, 35.0f, 23.0f, sc.WithAlpha(sc.a * 0.5f));
        } else {
            EllipseDashed(ui, c.x, c.y, 36.0f, 24.0f, kDim.WithAlpha(0.35f));
        }

        // La singularidad y su disco (fase 3). El disco va casi de canto
        // (0,28 del radio) porque la camara lo mira de frente.
        if (sim.singularityOnline) {
            constexpr float kTilt = 0.28f;
            Ellipse(ui, c.x, c.y, 24.0f, 24.0f * kTilt, UiColor{0.75f, 0.8f, 1.0f, 1.0f});
            Ellipse(ui, c.x, c.y, 18.0f, 18.0f * kTilt, UiColor{0.6f, 0.65f, 0.9f, 1.0f});
            // El agujero: un cuadrado del color del FONDO, no negro. Si fuera
            // negro se veria igual hoy y dejaria de verse el dia que la
            // pantalla tenga otro fondo.
            ui.AddRect(UiRect{c.x - 2.0f, c.y - 2.0f, 5.0f, 5.0f}, kBg);
            Frame(ui, ScreenRect{static_cast<int>(c.x) - 3, static_cast<int>(c.y) - 3, 7, 7}, kValue);
        } else {
            // El punto de convergencia vacio: una mira.
            ui.AddRect(UiRect{c.x - 3.0f, c.y, 7.0f, 1.0f}, kDim);
            ui.AddRect(UiRect{c.x, c.y - 3.0f, 1.0f, 7.0f}, kDim);
        }

        // Los laterales. El primero es el del fondo y se ve de punta; los otros
        // dos son los de las paredes y se ven de perfil (ver la cabecera).
        const std::vector<Laser*>& lateral = Lasers::Lateral();
        if (lateral.size() >= 3) {
            LaserEnd(ui, c.x, c.y - 30.0f, *lateral[0]);
            LaserBar(ui, static_cast<float>(in.x + 27), c.y, 1.0f, *lateral[1]);
            LaserBar(ui, static_cast<float>(in.Right() - 28), c.y, -1.0f, *lateral[2]);
        }

        // Los diagonales, desde las cuatro esquinas hacia el centro.
        const Point corners[4] = {
            {static_cast<float>(in.Right() - 12), static_cast<float>(in.y + 14)},
            {static_cast<float>(in.x + 11), static_cast<float>(in.y + 14)},
            {static_cast<float>(in.Right() - 12), static_cast<float>(in.Bottom() - 4)},
            {static_cast<float>(in.x + 11), static_cast<float>(in.Bottom() - 4)},
        };
        const std::vector<Laser*>& diagonal = Lasers::Diagonal();
        const int diagonals = std::min(static_cast<int>(diagonal.size()), 4);
        for (int i = 0; i < diagonals; ++i) {
            const Point from = corners[i];
            const float dx = c.x - from.x;
            const float dy = c.y - from.y;
            const float len = std::sqrt(dx * dx + dy * dy);
            if (len <= 0.0001f) continue;
            LaserDiag(ui, from, dx / len, dy / len, *diagonal[i]);
        }

        // Los haces hacia el centro, solo con la singularidad encendida. El
        // 0,7 del ciclo es un parpadeo asimetrico a proposito: encendido mas
        // tiempo del que esta apagado se lee como un haz que titila, y mitad y
        // mitad se lee como una luz de aviso.
        if (sim.singularityOnline && std::fmod(t * 6.0f, 1.0f) < 0.7f) {
            for (int i = 0; i < diagonals; ++i) {
                const Point from = corners[i];
                const float dx = c.x - from.x;
                const float dy = c.y - from.y;
                const float len = std::sqrt(dx * dx + dy * dy);
                if (len <= 0.0001f) continue;
                const float nx = dx / len, ny = dy / len;
                Line(ui, from.x + nx * 14.0f, from.y + ny * 14.0f, from.x + dx * 0.85f,
                     from.y + dy * 0.85f, kDiagonal.WithAlpha(0.5f));
            }
        }
    }

    // El color dice en que etapa esta el emisor, y es la misma lectura en las
    // tres formas de dibujarlo.
    UiColor LaserColor(const Laser& laser, const UiColor& base) const {
        switch (laser.Stage()) {
            case LaserStage::Online:
                return base;
            case LaserStage::Ready:
                return kValue;
            case LaserStage::Rising:
                // Subiendo: parpadea, porque es lo unico de los tres que esta
                // pasando AHORA.
                return std::fmod(AnimTime(), 0.4f) < 0.25f ? kAccent : Darkened(kAccent, 0.5f);
            case LaserStage::Hidden:
                break;
        }
        return kDim.WithAlpha(0.5f);
    }

    // Un lateral de pared, visto de perfil: una barra que apunta al centro.
    void LaserBar(UiDrawList& ui, float tipX, float tipY, float dir, const Laser& laser) {
        const UiColor color = LaserColor(laser, kLateral);
        constexpr float kLength = 18.0f;
        const float startX = tipX - dir * kLength;
        const ScreenRect r{static_cast<int>(std::min(startX, tipX)), static_cast<int>(tipY) - 2,
                           static_cast<int>(kLength), 5};

        if (laser.Stage() == LaserStage::Online) {
            ui.AddRect(UiRect{static_cast<float>(r.x), static_cast<float>(r.y),
                              static_cast<float>(r.w), static_cast<float>(r.h)},
                       color.WithAlpha(0.35f));
        }
        Frame(ui, r, color);
        // La recamara encendida, en la culata y no en la punta: es de donde
        // sale, y es lo que distingue "cargado" de "apuntando".
        if (laser.Stage() == LaserStage::Online) {
            ui.AddRect(UiRect{startX + dir * 5.0f - 1.0f, tipY - 1.0f, 3.0f, 3.0f},
                       Lightened(color, 0.4f));
        }
    }

    // El lateral del fondo, visto de punta: un cuadrado con el nucleo dentro.
    void LaserEnd(UiDrawList& ui, float cx, float cy, const Laser& laser) {
        const UiColor color = LaserColor(laser, kLateral);
        Frame(ui, ScreenRect{static_cast<int>(cx) - 4, static_cast<int>(cy) - 4, 9, 9}, color);
        if (laser.Stage() == LaserStage::Online) {
            ui.AddRect(UiRect{cx - 2.0f, cy - 2.0f, 5.0f, 5.0f}, color.WithAlpha(0.6f));
            ui.AddRect(UiRect{cx, cy, 1.0f, 1.0f}, Lightened(color, 0.5f));
        }
    }

    // Un diagonal: un tubo de doce pixeles apuntando al centro, dibujado con
    // sus cuatro aristas. No es un rectangulo rotado porque la UI no rota: son
    // dos lineas paralelas y sus dos tapas, que a este tamano es lo mismo.
    void LaserDiag(UiDrawList& ui, const Point& from, float dx, float dy, const Laser& laser) {
        const UiColor color = LaserColor(laser, kDiagonal);
        const float bx = from.x + dx * 12.0f;
        const float by = from.y + dy * 12.0f;
        const float nx = -dy, ny = dx; // la normal, para separar las dos paredes

        Line(ui, from.x + nx, from.y + ny, bx + nx, by + ny, color);
        Line(ui, from.x - nx, from.y - ny, bx - nx, by - ny, color);
        Line(ui, from.x + nx, from.y + ny, from.x - nx, from.y - ny, color);
        Line(ui, bx + nx, by + ny, bx - nx, by - ny, color);
        if (laser.Stage() == LaserStage::Online) {
            Line(ui, from.x, from.y, bx, by, color.WithAlpha(0.6f));
        }
    }

    // Una barra de potencia en doce segmentos. Segmentos y no una barra
    // continua: en una pantalla de 240 pixeles, un relleno de 0 a 1 sobre 116
    // pixeles de alto cambia de a menos de un pixel y parece congelado.
    void PowerBar(UiDrawList& ui, const ScreenRect& r, float value, const UiColor& color) {
        constexpr int kSegments = 12;
        const int segH = r.h / kSegments;
        if (segH <= 0) return;
        const float clamped = std::min(std::max(value, 0.0f), 1.0f);
        const int lit = static_cast<int>(std::floor(clamped * kSegments + 0.5f));
        for (int i = 0; i < kSegments; ++i) {
            const float y = static_cast<float>(r.Bottom() - (i + 1) * segH);
            ui.AddRect(UiRect{static_cast<float>(r.x), y, static_cast<float>(r.w),
                              static_cast<float>(segH - 1)},
                       i < lit ? color : kDim.WithAlpha(0.25f));
        }
    }

    // --- La columna del medio ---------------------------------------------

    void DrawMiddle(UiDrawList& ui, int x, const ReactorSim& sim) {
        constexpr int kW = 66;

        const ScreenRect disc = PanelBox(ui, ScreenRect{x, 14, kW, 42}, "ACC. DISC");
        if (sim.singularityOnline) {
            Row(ui, "SAT", Fixed(sim.discSaturation, 1, "%"), disc.x, disc.y, disc.w);
            Row(ui, "TEMP", Short(sim.discTemp), disc.x, disc.y + 9, disc.w);
            Row(ui, "SPIN", Short(sim.discSpin), disc.x, disc.y + 18, disc.w);
        } else {
            NoSignal(ui, disc);
        }

        const ScreenRect shield = PanelBox(ui, ScreenRect{x, 58, kW, 33}, "SHIELD");
        if (sim.shieldOnline) {
            // Los dos umbrales son los del original y no son simetricos: el
            // esfuerzo avisa por ARRIBA de 100 y la integridad por DEBAJO de
            // 70. Son las dos formas en que un escudo se pierde.
            Row(ui, "STRS", Fixed(sim.shieldStress, 0, "%"), shield.x, shield.y, shield.w,
                sim.shieldStress > 100.0f ? kWarn : kValue);
            Row(ui, "INTG", Fixed(sim.shieldIntegrity, 1, "%"), shield.x, shield.y + 9, shield.w,
                sim.shieldIntegrity < 70.0f ? kWarn : kValue);
        } else {
            NoSignal(ui, shield);
        }

        const ScreenRect lasers = PanelBox(ui, ScreenRect{x, 93, kW, 53}, "LASERS");
        if (sim.lasersOnline) {
            Row(ui, "LAT", Int(sim.latPower), lasers.x, lasers.y, lasers.w, kLateral);
            Row(ui, "DIA", Int(sim.diaPower), lasers.x, lasers.y + 9, lasers.w, kDiagonal);
            const UiColor tempColor =
                sim.temp > 9000.0f ? kWarn : (sim.temp > 5000.0f ? kAccent : kValue);
            Row(ui, "TEMP", Short(sim.temp), lasers.x, lasers.y + 18, lasers.w, tempColor);
            Row(ui, "INJ", Fixed(sim.injection, 1), lasers.x, lasers.y + 27, lasers.w);
        } else {
            NoSignal(ui, lasers);
        }
    }

    // --- La columna derecha -----------------------------------------------

    void DrawRight(UiDrawList& ui, int x, const ReactorSim& sim) {
        const int w = Width() - x;

        const ScreenRect core = PanelBox(ui, ScreenRect{x, 14, w, 59}, "CORE");
        if (sim.singularityOnline) {
            // NAN y no un numero enorme: el flujo se desborda de verdad cuando
            // el nucleo se desestabiliza, y el instrumento que lo mide no tiene
            // por que saber mentir bonito.
            const bool fluxOk = sim.coreFlux < 1e6f;
            Row(ui, "FLUX", fluxOk ? Short(sim.coreFlux) : std::string("NAN"), core.x, core.y, core.w,
                fluxOk ? kValue : kWarn);
            Row(ui, "MASS", Short(sim.coreMass * 1e6f) + "T", core.x, core.y + 9, core.w);
            Row(ui, "SPIN", Short(sim.coreSpin), core.x, core.y + 18, core.w);
            Row(ui, "CHRG", Fixed(sim.coreCharge, 0, "C"), core.x, core.y + 27, core.w);
            Row(ui, "ALGN", Fixed(sim.coreMisalign, 0, "U"), core.x, core.y + 36, core.w,
                sim.coreMisalign > 400.0f ? kWarn : kValue);
        } else {
            NoSignal(ui, core);
        }

        const ScreenRect out = PanelBox(ui, ScreenRect{x, 75, w, 24}, "OUTPUT");
        if (sim.lasersOnline) {
            // La simulacion lleva megavatios; la pantalla muestra vatios con
            // sufijo, asi que 3,9e6 MW se lee "3.9TW".
            Row(ui, "GEN", Short(sim.generation * 1e6f) + "W", out.x, out.y, out.w);
        } else {
            NoSignal(ui, out);
        }

        const ScreenRect seq = PanelBox(ui, ScreenRect{x, 101, w, 45}, "SEQUENCE");
        const ControlPanel& panel = GameWorld::Panel();
        for (int i = 0; i < 3; ++i) {
            UiColor color = kDim;
            const char* tag = "LOCK";
            switch (panel.StateOf(i + 1)) {
                case ButtonState::Done:
                    color = kOk;
                    tag = "DONE";
                    break;
                case ButtonState::Running:
                    color = std::fmod(AnimTime(), 0.4f) < 0.25f ? kAccent : kValue;
                    tag = "RUN";
                    break;
                case ButtonState::Ready:
                    color = kValue;
                    tag = "READY";
                    break;
                case ButtonState::Locked:
                    break;
            }
            char label[8];
            std::snprintf(label, sizeof(label), "%02d", i + 1);
            Row(ui, label, tag, seq.x, seq.y + i * 9, seq.w, color);
        }
    }
};

STRACE_REGISTER_SCRIPT(MonitorCentral)

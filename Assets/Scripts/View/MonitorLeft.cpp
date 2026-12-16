// El monitor izquierdo (200x100): potencia de los lasers y escudo. Port de
// `Proyectos godot/AN0MALY/scripts/monitor_left.gd`.
//
//   LATERAL / DIAG   objetivo (lo que pide la palanca) y potencia real
//   SHIELD           densidad e integridad (fase 2)
//   COOLANT          refrigeracion del escudo (fase 2)
//   grafica          historial: lateral, diagonal, temperatura, refrigeracion
//
// Es el primero que se porta de los cinco porque es el que ya tiene todo lo que
// necesita del otro lado: `ReactorSim` lleva desde R1 las 120 muestras del
// historial, tomadas cada 0,25 s, que es exactamente lo que la grafica dibuja.
// El dominio nunca supo que existia un monitor - solo calcula - y por eso se
// pudo escribir y probar antes que la pantalla.

#include "../Data/PanelTuning.h"
#include "MonitorScreen.h"

#include "Engine/Scripting/ScriptRegistry.h"

#include <algorithm>
#include <cmath>

using namespace strace;
using namespace anomaly;

class MonitorLeft : public MonitorScreen {
protected:
    const char* ScreenName() const override { return "MonitorIzq"; }
    const char* BootTitle() const override { return "POWER TELEMETRY"; }
    int Width() const override { return 200; }
    int Height() const override { return 100; }

    void DrawLive(UiDrawList& ui) override {
        const int w = Width();
        const int boxW = w / 4;
        const ReactorSim& sim = GameWorld::Sim();

        DrawPower(ui, ScreenRect{0, 0, boxW, 34}, "LATERAL", sim.latGoal, sim.latPower, kLateral,
                  sim.lasersOnline);
        DrawPower(ui, ScreenRect{boxW, 0, boxW, 34}, "DIAG", sim.diaGoal, sim.diaPower, kDiagonal,
                  sim.lasersOnline);
        DrawShield(ui, ScreenRect{boxW * 2, 0, boxW, 34}, sim);
        DrawCoolant(ui, ScreenRect{boxW * 3, 0, w - boxW * 3, 34}, sim);
        DrawChart(ui, ScreenRect{0, 35, w, Height() - 35}, sim);
    }

private:
    void DrawPower(UiDrawList& ui, const ScreenRect& r, const char* title, float goal, float power,
                   const UiColor& color, bool online) {
        const ScreenRect inner = PanelBox(ui, r, title);
        if (!online) {
            NoSignal(ui, inner);
            return;
        }
        Row(ui, "GOAL", Int(goal), inner.x, inner.y, inner.w);

        // La potencia real cambia de color mientras persigue al objetivo. Es la
        // unica pista de que la palanca ya se movio y el reactor todavia no
        // llego - o sea de la inercia, que es media mecanica del juego.
        const bool chasing = std::fabs(goal - power) > 1.0f;
        const bool blink = std::fmod(AnimTime(), 0.5f) < 0.3f;
        Row(ui, "PWR", Int(power), inner.x, inner.y + 9, inner.w,
            chasing && blink ? kAccent : color);
    }

    void DrawShield(UiDrawList& ui, const ScreenRect& r, const ReactorSim& sim) {
        const ScreenRect inner = PanelBox(ui, r, "SHIELD");
        if (!sim.shieldOnline) {
            NoSignal(ui, inner);
            return;
        }
        Row(ui, "DENS", Percent(sim.shieldDensity), inner.x, inner.y, inner.w, kCool);
        Row(ui, "INTG", Percent(sim.shieldIntegrity), inner.x, inner.y + 9, inner.w,
            sim.shieldIntegrity < 70.0f ? kWarn : kValue);
    }

    void DrawCoolant(UiDrawList& ui, const ScreenRect& r, const ReactorSim& sim) {
        const ScreenRect inner = PanelBox(ui, r, "COOLANT");
        if (!sim.shieldOnline) {
            NoSignal(ui, inner);
            return;
        }
        Row(ui, "ENG", Percent(sim.coolant), inner.x, inner.y, inner.w, kCool);

        const int bw = inner.w;
        Frame(ui, ScreenRect{inner.x, inner.y + 11, bw, 5}, kFrame);
        const int fill = static_cast<int>((bw - 2) * sim.coolant / 100.0f);
        if (fill > 0) {
            ui.AddRect(UiRect{static_cast<float>(inner.x + 1), static_cast<float>(inner.y + 12),
                              static_cast<float>(fill), 3.0f},
                       kCool);
        }
    }

    void DrawChart(UiDrawList& ui, const ScreenRect& r, const ReactorSim& sim) {
        Frame(ui, r, kFrame);
        const ScreenRect plot{r.x + 2, r.y + 10, r.w - 4, r.h - 12};

        // La leyenda, en el orden en que se dibujan las series.
        struct Series {
            const char* label;
            const UiColor& color;
        };
        const Series series[4] = {
            {"LAT", kLateral}, {"DIA", kDiagonal}, {"TMP", kHot}, {"CL", kCool}};

        int lx = r.x + 3;
        for (const Series& s : series) {
            Text(ui, s.label, lx, r.y + 2, s.color);
            lx += TextWidth(s.label) + 5;
        }
        TextRight(ui, "HISTORY", r.Right() - 3, r.y + 2, kTitle);

        // Rejilla punteada: un pixel si y dos no, en tres alturas.
        const UiColor grid = kDim.WithAlpha(0.35f);
        for (int i = 1; i < 4; ++i) {
            const int gy = plot.y + plot.h * i / 4;
            for (int gx = plot.x; gx < plot.Right(); gx += 3) {
                ui.AddRect(UiRect{static_cast<float>(gx), static_cast<float>(gy), 1.0f, 1.0f}, grid);
            }
        }

        if (!sim.lasersOnline) {
            NoSignal(ui, plot);
            return;
        }

        const auto& history = sim.History();
        if (history.size() < 2) return;

        // El eje X se reparte sobre el historial COMPLETO (120 muestras), no
        // sobre las que hay: asi la grafica se llena de derecha a izquierda
        // mientras se acumulan, en vez de estirarse y que las lineas parezcan
        // moverse solas al principio de la partida.
        const int total = tuning::kHistorySize;
        const int count = static_cast<int>(history.size());

        for (int k = 0; k < 4; ++k) {
            float previousX = 0.0f;
            float previousY = 0.0f;
            for (int i = 0; i < count; ++i) {
                const HistorySample& sample = history[static_cast<size_t>(i)];
                const float value = std::clamp(Channel(sample, k), 0.0f, 1.0f);
                const float x = std::floor(static_cast<float>(plot.Right() - 1) -
                                           static_cast<float>(count - 1 - i) *
                                               static_cast<float>(plot.w - 1) /
                                               static_cast<float>(total - 1) +
                                           0.5f);
                const float y = std::floor(static_cast<float>(plot.Bottom() - 1) -
                                           value * static_cast<float>(plot.h - 1) + 0.5f);
                if (i > 0) ui.AddLine(previousX, previousY, x, y, series[k].color, 1.0f);
                previousX = x;
                previousY = y;
            }
        }
    }

    static float Channel(const HistorySample& sample, int k) {
        switch (k) {
            case 0: return sample.lateral;
            case 1: return sample.diagonal;
            case 2: return sample.temp;
            default: return sample.coolant;
        }
    }
};

STRACE_REGISTER_SCRIPT(MonitorLeft)

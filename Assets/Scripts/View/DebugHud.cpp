// Un HUD de DIAGNOSTICO. No es de AN0MALY.
//
// ESTO NO ES `panel_hud.gd`. Ese esta portado en `View/PanelHud.cpp` y es otra
// cosa: etiquetas pegadas a cada palanca y a cada boton. Este de aqui no lo
// escribio nadie en Godot - lo escribi para R1, porque una rebanada que entrega
// una simulacion y un panel que responde es invisible sin algo que muestre los
// numeros, y los monitores de verdad son R2.
//
// Se deja en el arbol porque sigue siendo util -ver la temperatura y la
// inestabilidad mientras se mueve una palanca no lo da ninguna otra cosa
// todavia- pero NO va atado a la escena por defecto: tapa media pantalla a
// 320x180, que es la resolucion a la que el juego se juega. Para encenderlo:
//
//     strace scene set <proyecto> Node3D scripts=...,DebugHud
//
// Cuando los monitores de R2 muestren esto mismo dentro del mundo, este archivo
// se borra.

#include "../Services/GameWorld.h"
#include "../Services/Pointer.h"
#include "../Services/Views.h"

#include "Engine/Scene/GameObject.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiService.h"

#include <cstdio>
#include <string>

using namespace strace;
using namespace anomaly;

namespace {

const UiColor kInk = UiColor::Bytes(120, 255, 170);
const UiColor kDim = UiColor::Bytes(46, 92, 66);
const UiColor kWarn = UiColor::Bytes(255, 196, 64);
const UiColor kBad = UiColor::Bytes(255, 96, 80);
const UiColor kPanelBg = UiColor::Bytes(8, 14, 12, 205);

std::string Fixed(float value, int decimals) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.*f", decimals, static_cast<double>(value));
    return buffer;
}

UiColor AlarmColor(int alarm) { return alarm >= 2 ? kBad : (alarm == 1 ? kWarn : kInk); }

// Una barra de 0..1 con su marco. El relleno se redondea a pixel entero a
// proposito: media columna encendida es exactamente el suavizado que el panel
// Juego existe para detectar.
void Bar(UiDrawList& ui, float x, float y, float width, float height, float fraction,
         const UiColor& color) {
    ui.AddRectOutline(UiRect{x, y, width, height}, kDim, 1.0f);
    const float clamped = fraction < 0.0f ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
    const float filled = static_cast<float>(static_cast<int>((width - 2.0f) * clamped));
    if (filled > 0.0f) ui.AddRect(UiRect{x + 1.0f, y + 1.0f, filled, height - 2.0f}, color);
}

} // namespace

class DebugHud : public IScript {
public:
    void OnUpdate(float) override {
        UiDrawList& ui = UiService::Frame();
        const float w = UiService::Width();
        const float h = UiService::Height();
        if (w <= 0.0f || h <= 0.0f) return;

        const ControlPanel& panel = GameWorld::Panel();
        const ReactorSim& sim = GameWorld::Sim();

        ui.AddRect(UiRect{0.0f, 0.0f, w, 11.0f}, kPanelBg);
        const UiColor status = AlarmColor(sim.Alarm());
        ui.AddText(3.0f, 2.0f, ReactorStatusName(sim.Status()), status, 1);

        const std::string view = Views::Ready() ? Views::Current() : std::string("-");
        const float viewWidth = static_cast<float>(MeasureTextWidth(view, 1));
        ui.AddText(w - viewWidth - 3.0f, 2.0f, view, kDim, 1);

        float y = 15.0f;
        ui.AddText(3.0f, y, "FASES", kDim, 1);
        y += 9.0f;
        for (int phase = 1; phase <= 3; ++phase) {
            const ButtonState state = panel.StateOf(phase);
            const UiColor color = state == ButtonState::Done      ? kInk
                                  : state == ButtonState::Running ? kWarn
                                  : state == ButtonState::Ready   ? kInk
                                                                  : kDim;
            char line[48];
            std::snprintf(line, sizeof(line), "%d %s", phase, ButtonStateName(state));
            ui.AddText(3.0f, y, line, color, 1);
            if (state == ButtonState::Ready) ui.AddText(52.0f, y, "<", kInk, 1);
            y += 8.0f;
        }

        y += 4.0f;
        ui.AddText(3.0f, y, panel.LeversLocked() ? "PALANCAS (TAPADAS)" : "PALANCAS", kDim, 1);
        y += 9.0f;
        for (int i = 0; i < kLeverCount; ++i) {
            const Lever lever = static_cast<Lever>(i);
            const int level = panel.Level(lever);
            const UiColor color = panel.LeversLocked() ? kDim : kInk;
            ui.AddText(3.0f, y, LeverName(lever), color, 1);
            Bar(ui, 58.0f, y - 1.0f, 42.0f, 7.0f, static_cast<float>(level - 1) / 4.0f, color);
            ui.AddText(104.0f, y, std::to_string(level), color, 1);
            y += 8.0f;
        }

        const float rx = w - 96.0f;
        float ry = 15.0f;
        Readout(ui, rx, ry, "CORE", Fixed(sim.temp, 1) + " K", status);
        ry += 8.0f;
        Readout(ui, rx, ry, "LAT", Fixed(sim.latPower, 0), kInk);
        ry += 8.0f;
        Readout(ui, rx, ry, "DIA", Fixed(sim.diaPower, 0), kInk);
        ry += 8.0f;
        Readout(ui, rx, ry, "FAN", Fixed(sim.fanRpm, 0) + " RPM", kInk);
        ry += 8.0f;
        Readout(ui, rx, ry, "COOL", Fixed(sim.coolant, 1), kInk);
        ry += 8.0f;
        Readout(ui, rx, ry, "SHLD", Fixed(sim.shieldIntegrity, 0) + "%",
                sim.shieldIntegrity < 70.0f ? kWarn : kInk);
        ry += 10.0f;
        ui.AddText(rx, ry, "INSTAB", kDim, 1);
        Bar(ui, rx + 42.0f, ry - 1.0f, 50.0f, 7.0f, sim.instability, AlarmColor(sim.Alarm()));

        const GameObject* hovered = Pointer::Hovered();
        const std::string under = hovered ? hovered->name : std::string("-");
        ui.AddRect(UiRect{0.0f, h - 10.0f, w, 10.0f}, kPanelBg);
        ui.AddText(3.0f, h - 8.0f, Pointer::Dragging() ? ("ARRASTRANDO " + under) : under,
                   hovered ? kInk : kDim, 1);
    }

private:
    static void Readout(UiDrawList& ui, float x, float y, const char* label, const std::string& value,
                        const UiColor& color) {
        ui.AddText(x, y, label, kDim, 1);
        ui.AddText(x + 34.0f, y, value, color, 1);
    }
};

STRACE_REGISTER_SCRIPT(DebugHud)

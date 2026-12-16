// Las tres pantallas de la sala de apagado de emergencia. Port de
// `Proyectos godot/AN0MALY/scripts/emergency_screen.gd` mas la parte de
// `screen_panel.gd` que no era dibujar (buscar la superficie, medirla y
// registrar una vista 1:1).
//
// Van con el mismo script porque son tres lecturas del mismo subsistema, y CUAL
// es cada una lo dice el nombre de su malla:
//
//   MonitorDer  COOLANT    integridad de la refrigeracion: caudal, ruta,
//                          ventiladores, escudo, y si las reservas se vaciaron
//   MonitorIzq  THERMAL    el detalle critico del nucleo, con la barra que va de
//                          verde a rojo
//   MonitorUp   ENVELOPE   la barra completa, acostada (la pantalla de arriba es
//                          ancha y baja): una marca blanca dice donde esta el
//                          nucleo ahora y dos franjas grises en que rango sirve
//                          cada boton de la consola. Fuera de esos rangos, no se
//                          puede.
//
// La de arriba es la que hace que la sala se entienda: los dos botones con
// consecuencias se deciden por temperatura (ver `Core/EmergencyConsole.h`), y
// esta pantalla es donde el jugador ve si todavia esta a tiempo.
//
// EL ALTO SALE DE LA FORMA DE LA SUPERFICIE. Se fija el ancho (200 o 240) y el
// alto es el que respeta la proporcion del cristal. Ponerlo a mano es como se
// deforma el contenido: en el original la de arriba tenia un viewport casi
// cuadrado y el texto salia aplastado hasta no leerse.
//
// SE ENCIENDEN SOLAS, al primer frame. No tienen secuencia propia, y existen
// aunque la sala este cerrada: a traves del cristal de la puerta se ven.
//
// Y CADA UNA REGISTRA SU VISTA, a la distancia exacta para que un pixel de la
// pantalla sea un pixel del juego. Encuadrar los tres monitores juntos deja
// cada pantalla en un punado de pixeles y no se lee nada.

#include "MonitorScreen.h"

#include "../Data/CrisisTuning.h"
#include "../Data/EmergencyLayout.h"
#include "../Services/MeshPoints.h"
#include "../Services/Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/Text.h"

#include <DirectXMath.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace strace;
using namespace anomaly;
using namespace anomaly::emergency;

namespace {

constexpr float kToRadians = 0.0174532925f;

std::string Fixed(const char* fmt, float v) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), fmt, static_cast<double>(v));
    return buffer;
}

} // namespace

class EmergencyScreen : public MonitorScreen {
public:
    void OnStart() override {
        const std::string& name = gameObject->name;
        if (name == kMonitorLeft) {
            m_mode = Mode::Thermal;
        } else if (name == kMonitorUp) {
            m_mode = Mode::Envelope;
        } else {
            m_mode = Mode::Coolant;
        }

        m_glass = SubmeshNamed(*gameObject, kScreenMaterial);
        m_width = m_mode == Mode::Envelope ? kScreenWidthUp : kScreenWidth;
        m_height = 100;
        m_hasPlane = m_glass >= 0 && SubmeshPlaneWorld(*gameObject, m_glass, m_plane);
        if (m_hasPlane) {
            m_height = std::max(static_cast<int>(std::lround(m_width * m_plane.height / m_plane.width)), 8);
            FacePlaneIntoRoom();
        } else {
            Log::Warn(L"[r6b] " + Utf8ToWide(name) + L": no se encontro la superficie " +
                      Utf8ToWide(kScreenMaterial) + L" - la pantalla va a la malla entera y sin vista propia");
        }

        MonitorScreen::OnStart();
        m_powerPending = true;
        m_viewPending = m_hasPlane;
        Log::Info(L"[r6b] pantalla " + Utf8ToWide(ScreenName()) + L": " + std::to_wstring(m_width) + L"x" +
                  std::to_wstring(m_height) + L", submalla " + std::to_wstring(m_glass));
    }

    void OnUpdate(float deltaTime) override {
        // Al primer frame y no en OnStart: `GameRoot` apaga todos los monitores
        // al empezar una partida, y vacia las vistas registradas.
        if (m_powerPending) {
            m_powerPending = false;
            PowerOn();
        }
        if (m_viewPending) RegisterView();
        MonitorScreen::OnUpdate(deltaTime);
    }

protected:
    bool IsMain() const override { return false; }
    const char* ScreenName() const override {
        switch (m_mode) {
            case Mode::Thermal: return kViewCore;
            case Mode::Envelope: return kViewEnvelope;
            default: return kViewCooling;
        }
    }
    const char* BootTitle() const override {
        switch (m_mode) {
            case Mode::Thermal: return "CORE";
            case Mode::Envelope: return "ENVELOPE";
            default: return "COOLING";
        }
    }
    int Width() const override { return m_width; }
    int Height() const override { return m_height; }
    int ScreenSubmesh() const override { return m_glass; }

    void DrawLive(UiDrawList& ui) override {
        switch (m_mode) {
            case Mode::Coolant: DrawCoolant(ui); break;
            case Mode::Thermal: DrawThermal(ui); break;
            case Mode::Envelope: DrawEnvelope(ui); break;
        }
    }

private:
    enum class Mode { Coolant, Thermal, Envelope };

    // --- La vista 1:1 ------------------------------------------------------

    // La normal de la cara apunta a quien la ve si la malla esta bien hecha;
    // por las dudas se la da vuelta si apunta lejos de la mesa, que esta del
    // lado de la sala. Una vista registrada del lado de la pared mira la parte
    // de atras del monitor, y eso se ve como una vista negra.
    void FacePlaneIntoRoom() {
        const GameObject* table = nullptr;
        if (gameObject->parent) {
            for (const auto& child : gameObject->parent->children) {
                if (child && child->name == kTable) table = child.get();
            }
        }
        DirectX::XMFLOAT3 lo{}, hi{};
        if (!table || !SubtreeBoundsWorld(*table, lo, hi)) return;
        const float tx = (lo.x + hi.x) * 0.5f - m_plane.center.x;
        const float ty = (lo.y + hi.y) * 0.5f - m_plane.center.y;
        const float tz = (lo.z + hi.z) * 0.5f - m_plane.center.z;
        if (tx * m_plane.normal.x + ty * m_plane.normal.y + tz * m_plane.normal.z < 0.0f) {
            m_plane.normal = {-m_plane.normal.x, -m_plane.normal.y, -m_plane.normal.z};
        }
    }

    // De frente y a la distancia en que la pantalla mide `m_width` pixeles de
    // las 180 filas del juego; subida unos pixeles para que no quede debajo del
    // boton BACK. Es la cuenta de `screen_panel.gd::_register_view`.
    void RegisterView() {
        const GameObject* camera = FindActiveCamera(SceneService::Roots());
        if (!camera || !camera->camera) return;
        m_viewPending = false;

        const float tanHalf = std::tan(camera->camera->fovYDegrees * 0.5f * kToRadians);
        const float dist = kInternalRows * m_plane.width / (static_cast<float>(m_width) * 2.0f * tanHalf);
        const float pxPerM = static_cast<float>(m_width) / m_plane.width;
        const float raise = static_cast<float>(kScreenRaisePx) / pxPerM;

        const DirectX::XMFLOAT3& c = m_plane.center;
        const DirectX::XMFLOAT3& n = m_plane.normal;
        const DirectX::XMFLOAT3& u = m_plane.up;
        const DirectX::XMFLOAT3 eye{c.x + n.x * dist - u.x * raise, c.y + n.y * dist - u.y * raise,
                                    c.z + n.z * dist - u.z * raise};
        const DirectX::XMFLOAT3 target{eye.x - n.x, eye.y - n.y, eye.z - n.z};
        Views::Register(ScreenName(), eye, target, kViewRoom);
    }

    // --- La paleta de esta sala ----------------------------------------------

    static float Norm(float t) { return std::clamp(t / kEnvelopeTop, 0.0f, 1.0f); }

    // Verde (frio) -> amarillo -> rojo (critico).
    static UiColor Ramp(float f) {
        if (f < 0.5f) return Mix(kOk, kAccent, f * 2.0f);
        return Mix(kAccent, kWarn, (f - 0.5f) * 2.0f);
    }

    static UiColor HeatColor(float t) { return t < 120.0f ? kCool : Ramp(Norm(t)); }

    static std::string TempText(float t) { return t < 100.0f ? Fixed("%.1f", t) : Short(t); }

    void Rect(UiDrawList& ui, int x, int y, int w, int h, const UiColor& color) const {
        ui.AddRect(UiRect{static_cast<float>(x), static_cast<float>(y), static_cast<float>(w),
                          static_cast<float>(h)},
                   color);
    }

    void Meter(UiDrawList& ui, const ScreenRect& r, float f, const UiColor& color) const {
        Rect(ui, r.x, r.y, r.w, r.h, color.WithAlpha(0.18f));
        Rect(ui, r.x, r.y, static_cast<int>(std::lround(r.w * std::clamp(f, 0.0f, 1.0f))), r.h, color);
        Frame(ui, r, kFrame);
    }

    // La barra de verde a rojo: el color ES el dato.
    void GradientBar(UiDrawList& ui, const ScreenRect& r, float f) const {
        const int fill = static_cast<int>(std::lround(r.w * std::clamp(f, 0.0f, 1.0f)));
        for (int i = 0; i < r.w; ++i) {
            const UiColor c = Ramp(static_cast<float>(i) / std::max(r.w - 1, 1));
            Rect(ui, r.x + i, r.y, 1, r.h, i < fill ? c : Darkened(c, 0.72f));
        }
        Frame(ui, r, kFrame);
    }

    // --- Derecha: refrigeracion -----------------------------------------------

    void DrawCoolant(UiDrawList& ui) {
        const ReactorSim& sim = GameWorld::Sim();
        const bool purged = sim.purged;
        const ScreenRect inner =
            PanelBox(ui, ScreenRect{0, 0, Width(), Height()}, "COOLANT INTEGRITY", purged ? kWarn : kFrame);
        int y = inner.y + 2;
        const int col = inner.w;

        // El caudal: lo que de verdad llega al escudo.
        const float flow = std::clamp(sim.coolant / 100.0f, 0.0f, 1.0f);
        Text(ui, "FLOW", inner.x, y, kDim);
        TextRight(ui, Percent(flow * 100.0f), inner.Right(), y, flow < 0.35f ? kWarn : kValue);
        y += 9;
        Meter(ui, ScreenRect{inner.x, y, col, 5}, flow, purged ? kWarn : kCool);
        y += 10;

        Row(ui, "FANS", Int(sim.fanRpm) + " RPM", inner.x, y, col, sim.fanRpm < 100.0f ? kWarn : kValue);
        y += 9;
        Row(ui, "ROUTE", sim.route > 0.5f ? "OK" : "CUT", inner.x, y, col, sim.route > 0.5f ? kOk : kWarn);
        y += 9;
        Row(ui, "SHIELD", Percent(sim.shieldIntegrity), inner.x, y, col,
            sim.shieldIntegrity < 70.0f ? kWarn : kValue);
        y += 11;

        // Lo unico que importa de verdad: si quedan reservas.
        const std::string tag = purged ? "RESERVES EMPTY" : "RESERVES NOMINAL";
        const UiColor& tagColor = purged ? kWarn : kOk;
        const bool on = !purged || std::fmod(AnimTime(), 0.8f) < 0.55f;
        Frame(ui, ScreenRect{inner.x, y, col, 12}, on ? tagColor : Darkened(tagColor, 0.5f));
        Text(ui, tag, inner.x + (col - TextWidth(tag)) / 2, y + 3, on ? tagColor : Darkened(tagColor, 0.4f));
    }

    // --- Izquierda: el nucleo ---------------------------------------------------

    void DrawThermal(UiDrawList& ui) {
        const ReactorSim& sim = GameWorld::Sim();
        const float t = sim.temp;
        const ScreenRect inner = PanelBox(ui, ScreenRect{0, 0, Width(), Height()}, "CORE THERMAL", HeatColor(t));
        int y = inner.y + 2;
        const int col = inner.w;

        const std::string temp = TempText(t);
        Text(ui, "CORE", inner.x, y, kDim);
        Text(ui, temp, inner.x, y + 9, HeatColor(t), 2);
        Text(ui, "K", inner.x + TextWidth(temp, 2) + 3, y + 18, kDim);
        y += 28;

        GradientBar(ui, ScreenRect{inner.x, y, col, 7}, Norm(t));
        y += 12;

        Row(ui, "DISC", Short(sim.discTemp), inner.x, y, col);
        y += 9;
        Row(ui, "MASS", Fixed("%.2f", sim.coreMass), inner.x, y, col);
        y += 9;
        Row(ui, "INSTAB", Percent(sim.instability * 100.0f), inner.x, y, col,
            sim.instability > 0.5f ? kWarn : kValue);
        y += 9;

        const std::string status = ReactorStatusName(sim.Status());
        const UiColor& sc = sim.Alarm() > 0 ? kWarn : (t < 900.0f ? kCool : kValue);
        Text(ui, status, inner.x + (col - TextWidth(status)) / 2, y + 2, sc);
    }

    // --- Arriba: la envolvente --------------------------------------------------

    void DrawEnvelope(UiDrawList& ui) {
        const float t = GameWorld::Sim().temp;
        const int w = Width();
        const int h = Height();
        Frame(ui, ScreenRect{0, 0, w, h}, HeatColor(t));
        Text(ui, "THERMAL ENVELOPE", 4, 2, kTitle);
        TextRight(ui, TempText(t) + " K", w - 4, 2, HeatColor(t));

        // Acostada porque la pantalla es ancha y baja: frio a la izquierda,
        // critico a la derecha.
        const ScreenRect bar{4, 12, w - 8, std::max(h - 26, 6)};
        for (int i = 0; i < bar.w; ++i) {
            const float f = static_cast<float>(i) / std::max(bar.w - 1, 1);
            Rect(ui, bar.x + i, bar.y, 1, bar.h, Darkened(Ramp(f), 0.6f));
        }
        Frame(ui, bar, kFrame);

        // Los dos rangos, uno arriba y otro abajo del mismo carril: asi se leen
        // aunque se superpongan.
        Band(ui, bar, crisis::kPurgeUnlockTemp, crisis::kPurgeSafeTemp, "CRYO", 0);
        Band(ui, bar, 0.0f, crisis::kShutdownMaxTemp, "SHUTDN", 1);

        // Donde esta el nucleo ahora.
        const UiColor white = UiColor::Rgb(1.0f, 1.0f, 1.0f);
        const int x = bar.x + static_cast<int>(std::lround(Norm(t) * (bar.w - 1)));
        Rect(ui, x - 1, bar.y - 3, 2, bar.h + 6, white);
        Rect(ui, x - 3, bar.y - 5, 6, 2, white);

        // La escala, con los numeros a mano: `Short` escribiria 30000 como
        // "30.0K", que sirve para leer tendencias pero aqui confunde - estos
        // son los umbrales exactos con los que el jugador decide.
        for (float step : {0.0f, 0.5f, 1.0f}) {
            const int sx = bar.x + static_cast<int>(std::lround(step * (bar.w - 1)));
            const std::string v = std::to_string(static_cast<int>(step * kEnvelopeTop / 1000.0f)) + "K";
            const int tw = TextWidth(v);
            const int tx = std::clamp(sx - tw / 2, 1, w - tw - 1);
            Text(ui, v, tx, bar.Bottom() + 2, kDim);
        }
    }

    // Franja de "aqui este boton sirve" sobre el carril. `slot` 0 va pegada al
    // borde de arriba y 1 al de abajo.
    void Band(UiDrawList& ui, const ScreenRect& bar, float low, float high, const std::string& label,
              int slot) const {
        const int x0 = bar.x + static_cast<int>(std::lround(Norm(low) * (bar.w - 1)));
        const int x1 = bar.x + static_cast<int>(std::lround(Norm(high) * (bar.w - 1)));
        const int y = slot == 0 ? bar.y + 1 : bar.Bottom() - 4;
        const int wide = std::max(x1 - x0, 2);
        const UiColor edge = UiColor::Rgb(0.9f, 0.9f, 0.93f);
        Rect(ui, x0, y, wide, 3, UiColor{0.8f, 0.8f, 0.83f, 0.5f});
        Rect(ui, x0, y, 1, 3, edge);
        Rect(ui, x1 - 1, y, 1, 3, edge);
        const int tw = TextWidth(label);
        if (wide > tw + 4) Text(ui, label, x0 + (wide - tw) / 2, y - 2, edge);
    }

    Mode m_mode = Mode::Coolant;
    int m_glass = -1;
    int m_width = kScreenWidth;
    int m_height = 100;
    SurfacePlane m_plane;
    bool m_hasPlane = false;
    bool m_powerPending = false;
    bool m_viewPending = false;
};

STRACE_REGISTER_SCRIPT(EmergencyScreen)

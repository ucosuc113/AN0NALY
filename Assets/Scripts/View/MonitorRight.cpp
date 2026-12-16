// El monitor derecho (200x100): refrigeracion e inyeccion. Port de
// `Proyectos godot/AN0MALY/scripts/monitor_right.gd`.
//
//   COOLANT FANS    velocidad real (grande), objetivo, y un ventilador que gira
//                   a la velocidad real
//   PLASMA INJECT   tasa de inyeccion (grande) y el electron en orbita: mas
//                   rapido con mas energia, y la orbita tiembla y se deforma
//                   con la inestabilidad
//
// DURANTE EL DERRETIMIENTO CAMBIA DE TRABAJO: deja la telemetria y pasa a ser
// el tablero de reles del refrigerante (`Core/CoolantGrid`), y se opera con el
// raton. Cada banco es una columna y cada canal una celda; se elige uno por
// columna, y el caudal solo salta entre columnas vecinas si los canales estan
// pegados.
//
// El tablero no vive aqui: lo tiene `GameWorld`, porque quien lo LEE es el
// reactor y el reactor no puede depender de una pantalla. Este monitor solo lo
// dibuja y le pasa los clics. Cuando entra en juego lo decide el derretimiento
// (R6-d); hasta entonces la pantalla hace su trabajo de siempre.
//
// DEL CLIC A LA CELDA, CON LA MISMA CUENTA QUE EL DIBUJO. El acierto trae la UV
// del MODELO; `ScreenTexelAt` le aplica el mapa que el shader usa para dibujar y
// da el pixel de la pantalla, y ese pixel se busca en la misma geometria con la
// que se pintaron las celdas (`CellCenter`). Dos cuentas distintas - una para
// dibujar y otra para clicar - pintan la celda en un sitio y la hacen responder
// en otro, y el tablero es justo la pantalla donde eso se paga: en pleno
// derretimiento, un clic que cae en la celda de al lado es un rele que no cierra.
//
// LAS DOS ANIMACIONES SE INTEGRAN, no se derivan del reloj. El aspa del
// ventilador avanza `rpm * dt` y el electron `(1 + inyeccion) * dt`: si se
// calcularan como `f(tiempo)` darian un salto cada vez que cambia la velocidad,
// que es justo cuando el jugador esta mirando.

#include "../Services/Sfx.h"
#include "MonitorScreen.h"
#include "../Services/Views.h"

#include "../Services/MeshPoints.h"

#include "Engine/Scripting/ScriptRegistry.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace strace;
using namespace anomaly;

namespace {
constexpr float kTau = 6.28318530717958647692f;

float Wrap(float value, float high) {
    const float wrapped = std::fmod(value, high);
    return wrapped < 0.0f ? wrapped + high : wrapped;
}

// La geometria del tablero, en pixeles de la pantalla (200x100). Son los numeros
// del original: cinco columnas a 36 px y tres filas a 23, celdas de 13.
constexpr int kGridX0 = 30;
constexpr int kGridDx = 36;
constexpr int kGridY0 = 32;
constexpr int kGridDy = 23;
constexpr int kCell = 13;

// La chispa del corte. Un blanco calido y no el blanco de los valores: es una
// chispa, no un dato.
const UiColor kSpark = UiColor::Rgb(1.0f, 0.9f, 0.6f);
} // namespace

class MonitorRight : public MonitorScreen {
public:
    void OnStart() override {
        MonitorScreen::OnStart();
    }

    void OnDestroy() override {
        MonitorScreen::OnDestroy();
    }

    // --- El puntero -------------------------------------------------------
    //
    // Solo con el tablero en pantalla. Fuera de eso el monitor no responde,
    // pero sigue tapando el rayo (ver `Interactable::InteractEnabled`), que es
    // lo mismo que pasaba antes de que esto fuera clicable.

    // Desde la sala es un punto de mira como los otros dos; de cerca, el
    // clic es del enrutado.
    bool InteractEnabled() const override {
        return MonitorScreen::InteractEnabled() || (Focused() && RoutingLive());
    }
    bool Focused() const { return Views::Current() == ScreenName(); }

    void OnPointerExit() override { m_hoverCol = m_hoverRow = -1; }

    void OnPointerOver(const RaycastHit& hit) override {
        m_hoverCol = m_hoverRow = -1;
        if (!Focused() || !RoutingLive()) return;
        CellAtHit(hit, m_hoverCol, m_hoverRow);
    }

    void OnClicked(const RaycastHit& hit) override {
        if (!Focused()) {
            MonitorScreen::OnClicked(hit);
            return;
        }
        if (!RoutingLive()) return;
        int col = -1, row = -1;
        if (CellAtHit(hit, col, row) && GameWorld::Routing().Select(col, row)) {
            Sfx::Play("lever_tick", -6.0f, Sfx::Rand(0.95f, 1.1f));
        }
    }

protected:
    const char* ScreenName() const override { return "MonitorDer"; }
    const char* BootTitle() const override { return "COOLING SYSTEMS"; }
    int Width() const override { return 200; }
    int Height() const override { return 100; }

    void DrawLive(UiDrawList& ui) override {
        // El reloj se lleva al dia aunque la pantalla no dibuje: si no, al
        // volver, el ventilador pegaria un salto de varios minutos.
        const float dt = m_time - m_lastTime;
        m_lastTime = m_time;
        if (RoutingLive()) {
            DrawRouting(ui);
            return;
        }

        const ReactorSim& sim = GameWorld::Sim();
        m_fanAngle = Wrap(m_fanAngle + sim.fanRpm / 60.0f * kTau * 0.05f * dt, kTau);
        m_orbitAngle = Wrap(m_orbitAngle + (1.0f + sim.injection * 0.35f) * dt * 2.0f, kTau);

        const int half = Width() / 2;
        DrawFans(ui, ScreenRect{0, 0, half - 1, Height()}, sim);
        DrawInjection(ui, ScreenRect{half + 1, 0, Width() - half - 1, Height()}, sim);
    }

private:
    void DrawFans(UiDrawList& ui, const ScreenRect& r, const ReactorSim& sim) {
        const ScreenRect inner = PanelBox(ui, r, "COOLANT FANS");
        if (!sim.lasersOnline) {
            NoSignal(ui, inner);
            return;
        }
        Text(ui, "SPEED:", inner.x, inner.y + 2, kDim);
        Text(ui, Int(sim.fanRpm), inner.x, inner.y + 12, kValue, 2);
        Text(ui, "RPM", inner.x, inner.y + 29, kDim);
        Row(ui, "GOAL", Int(sim.fanGoal), inner.x, inner.Bottom() - 8, 50);

        // El ventilador: cuatro aspas, cada una dos lineas para que tenga
        // grosor sin necesitar un poligono.
        const float cx = static_cast<float>(inner.Right() - 20);
        const float cy = static_cast<float>(inner.Bottom() - 22);
        Circle(ui, cx, cy, 17.0f, kFrame);
        Circle(ui, cx, cy, 3.0f, kValue);
        for (int i = 0; i < 4; ++i) {
            const float a = m_fanAngle + kTau * static_cast<float>(i) / 4.0f;
            const float dx = std::cos(a), dy = std::sin(a);
            const float nx = -dy, ny = dx;
            const float tipX = cx + dx * 14.0f + nx * 3.0f;
            const float tipY = cy + dy * 14.0f + ny * 3.0f;
            const float rootX = cx + dx * 4.0f;
            const float rootY = cy + dy * 4.0f;
            Line(ui, rootX, rootY, tipX, tipY, kCool);
            Line(ui, rootX + nx * 2.0f, rootY + ny * 2.0f, tipX - nx * 2.0f, tipY - ny * 2.0f, kCool);
        }
    }

    void DrawInjection(UiDrawList& ui, const ScreenRect& r, const ReactorSim& sim) {
        const ScreenRect inner = PanelBox(ui, r, "PLASMA INJECT");
        if (!sim.lasersOnline) {
            NoSignal(ui, inner);
            return;
        }
        char rate[32];
        std::snprintf(rate, sizeof(rate), "%.1f", static_cast<double>(sim.injection));
        Text(ui, "RATE:", inner.x, inner.y + 2, kDim);
        Text(ui, rate, inner.x, inner.y + 12, kValue, 2);
        Text(ui, "G/S", inner.x, inner.y + 29, kDim);

        const float instability = sim.instability;
        Row(ui, "STAB", Percent((1.0f - instability) * 100.0f), inner.x, inner.Bottom() - 8, 50,
            instability > 0.5f ? kWarn : kValue);

        // El electron en orbita. La orbita se inclina y gira sola, y con la
        // inestabilidad se deforma: es la unica lectura de esa cifra que no es
        // un numero, y por eso se nota antes de leer nada.
        const float cx = static_cast<float>(inner.Right() - 20);
        const float cy = static_cast<float>(inner.Bottom() - 22);
        Circle(ui, cx, cy, 7.0f, kValue);
        Text(ui, "E-", static_cast<int>(cx) - 5, static_cast<int>(cy) - 3, kValue);

        const float tilt = 0.45f + 0.25f * std::sin(m_time * 0.7f);
        const float wobble = instability * 4.0f;
        const float rot = m_time * 0.4f;

        float px = 0.0f, py = 0.0f;
        for (int i = 0; i <= 40; ++i) {
            const float a = kTau * static_cast<float>(i) / 40.0f;
            const float radius = 16.0f + std::sin(a * 3.0f + m_time * 9.0f) * wobble;
            float x, y;
            OrbitPoint(a, radius, tilt, rot, x, y);
            x += cx;
            y += cy;
            if (i > 0) Line(ui, px, py, x, y, kFrame.WithAlpha(0.9f));
            px = x;
            py = y;
        }

        float ex, ey;
        OrbitPoint(m_orbitAngle, 16.0f, tilt, rot, ex, ey);
        ui.AddRect(UiRect{std::floor(cx + ex + 0.5f) - 1.0f, std::floor(cy + ey + 0.5f) - 1.0f, 3.0f, 3.0f},
                   kCool);
    }

    // --- El tablero de reles -----------------------------------------------

    bool RoutingLive() const {
        return GameWorld::Routing().Active() && CurrentState() == State::Live && !m_failed;
    }

    static void CellCenter(int col, int row, int& x, int& y) {
        x = kGridX0 + col * kGridDx;
        y = kGridY0 + row * kGridDy;
    }

    // La celda bajo un pixel, con dos pixeles de margen alrededor de cada una,
    // como el original: sin margen, el borde mismo de la celda no responde, y
    // es justo donde cae un clic apurado.
    static bool CellAt(int px, int py, int& col, int& row) {
        constexpr float kReach = kCell * 0.5f + 2.0f;
        for (int c = 0; c < CoolantGrid::kCols; ++c) {
            for (int r = 0; r < CoolantGrid::kRows; ++r) {
                int kx = 0, ky = 0;
                CellCenter(c, r, kx, ky);
                if (std::fabs(static_cast<float>(px - kx)) <= kReach &&
                    std::fabs(static_cast<float>(py - ky)) <= kReach) {
                    col = c;
                    row = r;
                    return true;
                }
            }
        }
        return false;
    }

    bool CellAtHit(const RaycastHit& hit, int& col, int& row) const {
        int px = 0, py = 0;
        if (!ScreenTexelAt(*gameObject, hit.uv, Width(), Height(), px, py)) return false;
        return CellAt(px, py, col, row);
    }

    void DrawRouting(UiDrawList& ui) {
        const CoolantGrid& grid = GameWorld::Routing();
        const int w = Width();
        const bool ok = grid.Flow();
        const UiColor& state = ok ? kOk : kWarn;
        PanelBox(ui, ScreenRect{0, 0, w, Height()}, "COOLANT ROUTING", state);

        // Entrada y salida, a la altura del canal elegido en el primer y el
        // ultimo banco: la tuberia de fuera sigue a la eleccion.
        int fx = 0, fy = 0, lx = 0, ly = 0;
        const int last = CoolantGrid::kCols - 1;
        CellCenter(0, grid.Selected(0), fx, fy);
        CellCenter(last, grid.Selected(last), lx, ly);
        Text(ui, "IN", 6, fy - 3, kDim);
        Text(ui, "OUT", w - 20, ly - 3, kDim);
        Pipe(ui, 18.0f, static_cast<float>(fy), static_cast<float>(fx), static_cast<float>(fy),
             !grid.IsBurned(0, grid.Selected(0)), ok);
        Pipe(ui, static_cast<float>(lx), static_cast<float>(ly), static_cast<float>(w - 22),
             static_cast<float>(ly), !grid.IsBurned(last, grid.Selected(last)), ok);

        // Los tramos entre bancos: cortados si los canales no estan pegados.
        for (int c = 0; c < last; ++c) {
            int ax = 0, ay = 0, bx = 0, by = 0;
            CellCenter(c, grid.Selected(c), ax, ay);
            CellCenter(c + 1, grid.Selected(c + 1), bx, by);
            Pipe(ui, static_cast<float>(ax), static_cast<float>(ay), static_cast<float>(bx),
                 static_cast<float>(by), std::abs(grid.Selected(c) - grid.Selected(c + 1)) <= 1, ok);
        }

        for (int c = 0; c < CoolantGrid::kCols; ++c) {
            for (int r = 0; r < CoolantGrid::kRows; ++r) DrawCell(ui, grid, c, r);
        }

        // El estado, abajo. El corte parpadea y el nominal no: lo que esta bien
        // no tiene por que pedir atencion.
        const bool on = ok || std::fmod(AnimTime(), 0.7f) < 0.45f;
        const UiColor color = on ? state : Darkened(state, 0.5f);
        if (ok) {
            TextCentered(ui, "FLOW NOMINAL", Height() - 9, color);
        } else {
            WarningCentered(ui, "FLOW INTERRUPTED", Height() - 9, color);
        }
    }

    // Un tramo de tuberia. Entero, del color del caudal; cortado, en rojo con un
    // hueco en el medio y una chispa que salta en el corte.
    void Pipe(UiDrawList& ui, float ax, float ay, float bx, float by, bool joined, bool flow) const {
        if (joined) {
            Line(ui, ax, ay, bx, by, flow ? kOk : Darkened(kCool, 0.3f));
            return;
        }
        const float mx = (ax + bx) * 0.5f;
        const float my = (ay + by) * 0.5f;
        const float dx = bx - ax, dy = by - ay;
        const float len = std::sqrt(dx * dx + dy * dy);
        const float gx = len > 0.0f ? dx / len * 5.0f : 0.0f;
        const float gy = len > 0.0f ? dy / len * 5.0f : 0.0f;
        Line(ui, ax, ay, mx - gx, my - gy, kWarn);
        Line(ui, mx + gx, my + gy, bx, by, kWarn);
        if (std::fmod(AnimTime(), 0.4f) < 0.2f) {
            ui.AddRect(UiRect{std::floor(mx + 0.5f) - 1.0f, std::floor(my + 0.5f) - 1.0f, 3.0f, 3.0f},
                       kSpark);
        }
    }

    void DrawCell(UiDrawList& ui, const CoolantGrid& grid, int c, int r) const {
        int kx = 0, ky = 0;
        CellCenter(c, r, kx, ky);
        const ScreenRect box{kx - kCell / 2, ky - kCell / 2, kCell, kCell};
        const bool chosen = grid.Selected(c) == r;
        const bool hovered = m_hoverCol == c && m_hoverRow == r;

        if (grid.IsBurned(c, r)) {
            // Un aspa: el canal se quemo. Pixel a pixel y no con dos lineas,
            // como el original, para que las dos diagonales salgan identicas -
            // una linea rasterizada puede caer con un escalon distinto en cada
            // sentido.
            Frame(ui, box, Darkened(kWarn, 0.4f));
            for (int i = 0; i < kCell - 4; ++i) {
                ui.AddRect(UiRect{static_cast<float>(box.x + 2 + i), static_cast<float>(box.y + 2 + i),
                                  1.0f, 1.0f},
                           kWarn);
                ui.AddRect(UiRect{static_cast<float>(box.Right() - 3 - i),
                                  static_cast<float>(box.y + 2 + i), 1.0f, 1.0f},
                           kWarn);
            }
            return;
        }
        const UiRect dot{static_cast<float>(kx - 1), static_cast<float>(ky - 1), 3.0f, 3.0f};
        if (chosen) {
            const UiColor& fill = grid.Flow() ? kOk : kWarn;
            ui.AddRect(UiRect{static_cast<float>(box.x), static_cast<float>(box.y),
                              static_cast<float>(box.w), static_cast<float>(box.h)},
                       fill.WithAlpha(0.25f));
            Frame(ui, box, fill);
            ui.AddRect(dot, fill);
            return;
        }
        Frame(ui, box, hovered ? kValue : kDim);
        if (hovered) ui.AddRect(dot, kValue);
    }

    // Un punto de la orbita: una elipse achatada por `tilt` y despues girada.
    static void OrbitPoint(float a, float radius, float tilt, float rot, float& outX, float& outY) {
        const float x = std::cos(a) * radius;
        const float y = std::sin(a) * radius * tilt;
        const float c = std::cos(rot), s = std::sin(rot);
        outX = x * c - y * s;
        outY = x * s + y * c;
    }

    float m_lastTime = 0.0f;
    // La celda bajo el puntero, o -1.
    int m_hoverCol = -1;
    int m_hoverRow = -1;
    float m_fanAngle = 0.0f;
    float m_orbitAngle = 0.0f;
};

STRACE_REGISTER_SCRIPT(MonitorRight)

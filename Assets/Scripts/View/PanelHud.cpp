// El HUD del panel de control. Port de
// `Proyectos godot/AN0MALY/scripts/panel_hud.gd`.
//
// NO es un bloque de telemetria en una esquina: son etiquetas pegadas a cada
// modulo 3D, proyectadas desde el mundo al pixel.
//
//   palancas -> un medidor de 5 segmentos JUSTO ENCIMA de la columna de
//               numeros de la placa, con una marca del nivel actual al lado, y
//               una etiqueta con el simbolo de esa palanca y su nivel (o un
//               candado si todavia estan tapadas).
//   botones  -> una etiqueta 01/02/03 sobre cada bolita: candado si esta
//               bloqueado, esquinas naranjas que laten si es el que toca,
//               parpadeo mientras su fase corre, verde si ya se hizo.
//
// POR QUE EXISTE, QUE NO ES DECORACION
//
// El original lo dice en su primera linea: la franja del panel tiene unas 63
// filas, y ahi las texturas de las placas -numeros de 5x7, simbolos de 15x9-
// quedan mas chicas que su tamano nativo y NO SE LEEN. El HUD las vuelve a
// dibujar nitidas encima. O sea que sin esto el panel es ilegible a la escala a
// la que se juega.
//
// DOS DIFERENCIAS CON EL ORIGINAL, Y LAS DOS SE CIERRAN SOLAS
//
// 1. Se dibuja a pantalla completa y no sobre la franja de `split_view`, por lo
//    mismo que la vista del panel todavia no es partida: dos camaras del mismo
//    mundo en un frame es M4-b. Los puntos de anclaje ya son los correctos, asi
//    que cuando la franja exista lo que cambia es de que camara sale la matriz
//    y cuanto hay que sumarle a la Y.
// 2. El candado se dibuja aparte y no como un glifo. En Godot es un caracter
//    mas de `pixel_font.gd`; el `PixelFont` del motor trae los 95 del ASCII y
//    ninguno de los que AN0MALY agrego. Ver Data/PanelIcons.h.
//
// Los puntos de anclaje salen de la GEOMETRIA (Services/MeshPoints.h), igual
// que en Godot: mover la placa en el editor mueve tambien su medidor.

#include "../Data/PanelIcons.h"
#include "../Data/PanelLayout.h"
#include "../Data/PanelTuning.h"
#include "../Services/AlertOverlay.h"
#include "../Services/CinematicBars.h"
#include "../Services/GameWorld.h"
#include "../Services/HudOverlays.h"
#include "../Services/ViewTravel.h"
#include "../Services/SplitView.h"
#include "../Services/MeshPoints.h"
#include "../Services/Views.h"

#include "Engine/Project.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiService.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace strace;
using namespace anomaly;

namespace {

// Los colores del original, tal cual.
const UiColor kFrame = UiColor::Rgb(0.30f, 0.30f, 0.33f);
const UiColor kFill = UiColor::Rgba(0.02f, 0.02f, 0.025f, 0.85f);
const UiColor kDim = UiColor::Rgb(0.42f, 0.42f, 0.45f);
const UiColor kText = UiColor::Rgb(0.96f, 0.95f, 0.92f);
const UiColor kAccent = UiColor::Rgb(1.0f, 0.52f, 0.14f);
const UiColor kDone = UiColor::Rgb(0.45f, 1.0f, 0.55f);

// `Color.darkened(k)` de Godot: hacia el negro, sin tocar el alfa.
UiColor Darken(const UiColor& color, float amount) {
    const float k = 1.0f - amount;
    return UiColor{color.r * k, color.g * k, color.b * k, color.a};
}

float Round(float v) { return std::floor(v + 0.5f); }

// Un marco de un pixel. Cuatro rectangulos y no AddRectOutline porque el
// original dibuja exactamente estos cuatro, y en una interfaz de pixeles la
// diferencia de un pixel en una esquina se ve.
void Frame(UiDrawList& ui, float x, float y, float w, float h, const UiColor& color) {
    ui.AddRect(UiRect{x, y, w, 1.0f}, color);
    ui.AddRect(UiRect{x, y + h - 1.0f, w, 1.0f}, color);
    ui.AddRect(UiRect{x, y, 1.0f, h}, color);
    ui.AddRect(UiRect{x + w - 1.0f, y, 1.0f, h}, color);
}

// Las esquinas que laten alrededor del boton que toca: cuatro angulos de 4
// pixeles de brazo, uno por esquina.
void Brackets(UiDrawList& ui, float x, float y, float w, float h, const UiColor& color) {
    constexpr float kArm = 4.0f;
    const float x0 = x, y0 = y, x1 = x + w - 1.0f, y1 = y + h - 1.0f;
    const float corners[4][2] = {{x0, y0}, {x1, y0}, {x0, y1}, {x1, y1}};
    for (const auto& corner : corners) {
        const float cx = corner[0], cy = corner[1];
        const float sx = cx == x0 ? 1.0f : -1.0f;
        const float sy = cy == y0 ? 1.0f : -1.0f;
        ui.AddRect(UiRect{std::min(cx, cx + sx * (kArm - 1.0f)), cy, kArm, 1.0f}, color);
        ui.AddRect(UiRect{cx, std::min(cy, cy + sy * (kArm - 1.0f)), 1.0f, kArm}, color);
    }
}

// Godot: fmod(t, period) < on. Un parpadeo, no una senoide - la interfaz es de
// pixeles y un desvanecido no tendria donde caer.
bool Blink(float time, float period, float on) { return std::fmod(time, period) < on; }

struct LeverAnchors {
    bool ok = false;
    DirectX::XMFLOAT3 first{}; // el centro del "1" de la placa
    DirectX::XMFLOAT3 last{};  // el del "5"
    DirectX::XMFLOAT3 icon{};  // el del simbolo
};

} // namespace

class PanelHud : public IScript {
public:
    void OnUpdate(float deltaTime) override {
        // La franja PRIMERO y los instrumentos encima: al reves, la imagen de la
        // franja tapaba las etiquetas y no se veia ninguna.
        SplitView::Draw(UiService::Frame(), deltaTime);
        DrawPanel(deltaTime);

        // El contorno y la barra BACK van aqui para quedar encima de la franja.
        DrawHoverOutline(*gameObject, deltaTime);
        DrawMonitorNav(deltaTime);
        DrawBackBar(deltaTime);
        view_travel::Draw(deltaTime); // encima de todo

        // EL AVISO DE CRISIS, encima de la franja y debajo de las franjas de
        // cine. Encima de la franja porque es informacion y la franja es una
        // camara: un "CONTAINMENT FAILURE" tapado por la vista del panel seria
        // exactamente lo que no puede pasar. Y siempre, como las franjas de cine
        // y por lo mismo - la crisis ocurre en cualquier vista, no solo en la del
        // panel.
        AlertOverlay::Draw(UiService::Frame(), deltaTime);

        // Las franjas de cine, SIEMPRE y AL FINAL. Al final porque van encima
        // de todo - eso es lo que las hace franjas - y siempre porque una
        // secuencia puede correr con la camara en cualquier vista, mientras que
        // el HUD del panel solo se dibuja en la suya.
        CinematicBars::Draw(deltaTime);
    }

private:
    void DrawPanel(float deltaTime) {
        m_time += deltaTime;

        // Solo en la vista del panel: en Godot el HUD vive dentro de la franja
        // de split_view, que solo existe ahi. Desde la sala, estas etiquetas
        // sobre un panel de diez pixeles serian ruido.
        if (!Views::Ready() || Views::Current() != "Panel" || !SceneService::HasScene()) {
            m_boot = 0.0f;
            return;
        }

        // Los mandos se ven en la FRANJA: se proyecta con su camara y su tamano,
        // y despues se baja hasta donde esta en la pantalla. Sin franja (no hay
        // camara hija) se usa la principal, a pantalla completa.
        const bool pane = SplitView::IsOpen() && SplitView::PaneCamera();
        const GameObject* camera = pane ? SplitView::PaneCamera() : FindActiveCamera(SceneService::Roots());
        if (!camera || !camera->camera) return;

        const float w = UiService::Width();
        const float h = pane ? SplitView::PaneHeight() : UiService::Height();
        if (w <= 0.0f || h <= 0.0f) return;
        const float offset = pane ? SplitView::PaneTop() + SplitView::SlideOffset() : 0.0f;

        const DirectX::XMMATRIX viewProj =
            ComputeGameCameraView(*camera) *
            ComputeGameCameraProjection(*camera->camera, ProjectType::Project3D, w / h) *
            // De la franja a la pantalla, en coordenadas de recorte: asi todo lo
            // que ya proyectaba con `w` y `h` sigue valiendo.
            DirectX::XMMatrixScaling(1.0f, h / UiService::Height(), 1.0f) *
            DirectX::XMMatrixTranslation(0.0f, 1.0f - (2.0f * offset + h) / UiService::Height(), 0.0f);

        m_boot += deltaTime;
        if (!m_scanned) Scan();

        UiDrawList& ui = UiService::Frame();
        const float screenH = pane ? UiService::Height() : h;
        DrawInstruments(ui, viewProj, w, screenH, deltaTime);
        // Las etiquetas se encienden una tras otra, como una consola arrancando.
        for (int i = 0; i < kLeverCount; ++i) {
            if (m_boot > 0.45f + i * 0.07f) {
                DrawLever(ui, viewProj, w, screenH, static_cast<Lever>(i), m_levers[i]);
            }
        }
        for (int i = 0; i < 3; ++i) {
            if (m_boot > 0.75f + i * 0.07f) {
                DrawButton(ui, viewProj, w, screenH, i + 1, m_buttons[i], m_buttonsOk[i]);
            }
        }
    }

    // --- Instrumentos en vivo ----------------------------------------------
    // Las pantallas hundidas de la consola (Blender/consola.py, mismas medidas).
    // La pantalla "hacia arriba" es -X y "a la derecha" es +Z.
    static bool ScreenRect(const DirectX::XMMATRIX& viewProj, float w, float h, float x0, float x1,
                           float z0, float z1, UiRect& out) {
        DirectX::XMFLOAT2 a{}, b{};
        if (!WorldToScreen(viewProj, {x0, -0.591f, z0}, w, h, a)) return false;
        if (!WorldToScreen(viewProj, {x1, -0.591f, z1}, w, h, b)) return false;
        const float left = Round(std::min(a.x, b.x)), top = Round(std::min(a.y, b.y));
        out = UiRect{left, top, Round(std::max(a.x, b.x)) - left, Round(std::max(a.y, b.y)) - top};
        return true;
    }

    // Una columna de segmentos de 2 px con su letra debajo.
    static void Meter(UiDrawList& ui, float x, float y, float width, float height, float value,
                      const char* label, const UiColor& color) {
        // Fondo propio: la pantalla modelada recibe la luz de la sala y sola no
        // queda lo bastante oscura.
        ui.AddRect(UiRect{x - 2.0f, y - 2.0f, width + 4.0f, height + 3.0f}, kFill);
        Brackets(ui, x - 2.0f, y - 2.0f, width + 4.0f, height + 3.0f, kFrame);
        const int count = static_cast<int>((height - 9.0f) / 3.0f);
        const int lit = static_cast<int>(std::lround(std::clamp(value, 0.0f, 1.0f) * count));
        for (int i = 0; i < count; ++i) {
            const float sy = y + (count - 1 - i) * 3.0f;
            // Los dos ultimos segmentos son la zona roja.
            const UiColor on = i >= count - 2 ? UiColor::Rgb(1.0f, 0.18f, 0.12f) : color;
            ui.AddRect(UiRect{x, sy, width, 2.0f}, i < lit ? on : Darken(kFrame, 0.2f));
        }
        if (label) {
            ui.AddText(x + std::floor((width - 5.0f) * 0.5f), y + height - 7.0f, label, kDim, 1);
        }
    }

    void DrawInstruments(UiDrawList& ui, const DirectX::XMMATRIX& viewProj, float w, float h, float dt) {
        const ReactorSim& sim = GameWorld::Sim();
        const ControlPanel& panel = GameWorld::Panel();
        const int alarm = sim.Alarm();

        // Lo que se muestra PERSIGUE al valor real: una aguja con inercia.
        const float goal[3] = {
            std::clamp(sim.temp / tuning::kHotTemp, 0.0f, 1.0f),
            std::clamp((panel.Level(Lever::Lateral) + panel.Level(Lever::Diagonal)) / 10.0f, 0.0f, 1.0f),
            std::clamp(sim.instability, 0.0f, 1.0f)};
        float show[3];
        for (int i = 0; i < 3; ++i) {
            m_shown[i] += (goal[i] - m_shown[i]) * std::min(dt * 4.0f, 1.0f);
            show[i] = m_shown[i];
            // Al encenderse, las agujas barren de punta a punta y vuelven.
            if (m_boot < 0.9f) show[i] = std::sin(std::clamp((m_boot - 0.25f) / 0.65f, 0.0f, 1.0f) * 3.14159265f);
            // Con peligro, tiemblan.
            else if (alarm >= 2) show[i] += std::sin(m_time * 41.0f + i * 2.1f) * 0.05f;
        }

        UiRect left{}, right{}, status{};
        if (ScreenRect(viewProj, w, h, -1.553f, -1.347f, -0.243f, -0.097f, left)) {
            const float bar = std::floor((left.width - 9.0f) / 2.0f);
            Meter(ui, left.x + 3.0f, left.y + 3.0f, bar, left.height - 5.0f, show[0], "T", kAccent);
            Meter(ui, left.x + 6.0f + bar, left.y + 3.0f, bar, left.height - 5.0f, show[1], "E", kText);
        }
        if (ScreenRect(viewProj, w, h, -1.553f, -1.347f, 0.994f, 1.083f, right)) {
            const bool flash = alarm >= 2 && Blink(m_time, 0.4f, 0.2f);
            Meter(ui, right.x + 4.0f, right.y + 3.0f, right.width - 8.0f, right.height - 5.0f, show[2], "!",
                  flash ? kText : kAccent);
        }
        // El estado del reactor va en la PESTANA de la franja (donde decia
        // "CONTROL PANEL"): sobre la consola lo tapaban las etiquetas.
        if (SplitView::IsOpen()) {
            status = UiRect{std::floor(w * 0.5f) - 74.0f, SplitView::PaneTop() - 11.0f, 148.0f, 11.0f};
            ui.AddRect(status, UiColor::Rgb(0.0f, 0.0f, 0.0f));
            Frame(ui, status.x, status.y, status.width, status.height, alarm >= 2 ? kAccent : kFrame);
            // Se escribe letra a letra al abrir y cada vez que cambia.
            const std::string name = ReactorStatusName(sim.Status());
            if (name != m_status) {
                m_status = name;
                m_typed = 0.0f;
            }
            if (m_boot > 0.35f) m_typed += dt * 34.0f;
            const std::string typed = name.substr(0, static_cast<size_t>(std::min(m_typed, (float)name.size())));
            const UiColor color = alarm >= 2 ? (Blink(m_time, 0.5f, 0.3f) ? UiColor::Rgb(1.0f, 0.18f, 0.12f) : kText)
                                  : alarm == 1 ? kAccent
                                               : kText;
            const float y = status.y + std::floor((status.height - 7.0f) * 0.5f);
            const float tw = static_cast<float>(MeasureTextWidth(name, 1));
            const float x = status.x + std::floor((status.width - tw) * 0.5f);
            ui.AddText(x, y, typed, color, 1);
            // Pulso: tres cuadritos a cada lado que corren hacia el centro, mas
            // rapido cuanto peor esta la cosa.
            const int step = static_cast<int>(m_time * (3.0f + alarm * 4.0f)) % 3;
            for (int i = 0; i < 3; ++i) {
                const UiColor dot = i == step ? color : Darken(kFrame, 0.4f);
                ui.AddRect(UiRect{status.x + 3.0f + i * 5.0f, y + 2.0f, 3.0f, 3.0f}, dot);
                ui.AddRect(UiRect{status.x + status.width - 6.0f - i * 5.0f, y + 2.0f, 3.0f, 3.0f}, dot);
            }
        }
    }

    // Una sola vez: las placas no se mueven, asi que sus puntos de anclaje son
    // los mismos toda la partida. Es lo que hace el `_scanned` del original.
    void Scan() {
        m_scanned = true;
        const auto& roots = SceneService::Roots();

        for (int i = 0; i < kLeverCount; ++i) {
            const layout::LeverNodes* nodes = layout::LeverById(static_cast<Lever>(i));
            if (!nodes) continue;
            const GameObject* plate =
                FindByPath(roots, std::string(layout::kRoomRoot) + "/" + nodes->plate);
            if (!plate) continue;

            LeverAnchors anchors;
            anchors.ok = SubmeshCenterWorld(*plate, "1", anchors.first) &&
                         SubmeshCenterWorld(*plate, "5", anchors.last) &&
                         IconQuadCenterWorld(*plate, anchors.icon);
            m_levers[i] = anchors;
        }

        for (int i = 0; i < 3; ++i) {
            const GameObject* button =
                FindByPath(roots, std::string(layout::kRoomRoot) + "/" + layout::kPhaseButtons[i]);
            m_buttonsOk[i] = button && SubtreeCenterWorld(*button, m_buttons[i]);
        }
    }

    void DrawLever(UiDrawList& ui, const DirectX::XMMATRIX& viewProj, float w, float h, Lever lever,
                   const LeverAnchors& anchors) {
        if (!anchors.ok) return;

        DirectX::XMFLOAT2 p1{}, p5{}, pi{};
        if (!WorldToScreen(viewProj, anchors.first, w, h, p1)) return;
        if (!WorldToScreen(viewProj, anchors.last, w, h, p5)) return;
        if (!WorldToScreen(viewProj, anchors.icon, w, h, pi)) return;
        p1 = {Round(p1.x), Round(p1.y)};
        p5 = {Round(p5.x), Round(p5.y)};

        const ControlPanel& panel = GameWorld::Panel();
        const bool locked = panel.LeversLocked();
        const int level = panel.Level(lever);
        const icons::PanelIcon icon = icons::IconFor(lever);
        const UiColor group = icons::IconColor(icon);

        // El medidor, sobre la columna de numeros de la placa.
        const float top = std::min(p1.y, p5.y) - 3.0f;
        const float bottom = std::max(p1.y, p5.y) + 3.0f;
        const float mx = Round((p1.x + p5.x) * 0.5f);
        ui.AddRect(UiRect{mx - 4.0f, top, 9.0f, bottom - top}, kFill);
        Frame(ui, mx - 4.0f, top, 9.0f, bottom - top, kFrame);

        for (int i = 1; i <= 5; ++i) {
            const float t = static_cast<float>(i - 1) / 4.0f;
            const float sx = Round(p1.x + (p5.x - p1.x) * t);
            const float sy = Round(p1.y + (p5.y - p1.y) * t);
            UiColor segment;
            if (locked) {
                segment = Darken(kDim, 0.4f);
            } else if (i <= level) {
                const UiColor levelColor = icons::LevelColor(i);
                // El nivel actual a pleno y los de debajo apagados: asi se lee
                // de un vistazo en que numero esta sin tener que contar.
                segment = i == level ? levelColor : Darken(levelColor, 0.45f);
            } else {
                segment = Darken(kDim, 0.55f);
            }
            ui.AddRect(UiRect{sx - 2.0f, sy - 1.0f, 5.0f, 3.0f}, segment);
        }

        if (!locked) {
            const float t = static_cast<float>(level - 1) / 4.0f;
            const float cy = Round(p1.y + (p5.y - p1.y) * t);
            ui.AddRect(UiRect{mx + 6.0f, cy - 1.0f, 2.0f, 3.0f}, icons::LevelColor(level));
        }

        // La etiqueta: simbolo + nivel, centrada sobre el simbolo de la placa.
        const float boxW = 29.0f;
        const float boxH = 13.0f;
        float boxX = Round(pi.x) - 14.0f;
        // Nunca encima del medidor: si se cruzan, la etiqueta sube.
        const float boxY = std::min(Round(pi.y) - 6.0f, top - boxH - 1.0f);
        ui.AddRect(UiRect{boxX, boxY, boxW, boxH}, kFill);
        Frame(ui, boxX, boxY, boxW, boxH, locked ? kDim : group);
        icons::DrawIcon(ui, icon, boxX + 2.0f, boxY + 2.0f, locked ? kDim : group);

        if (locked) {
            icons::DrawPadlock(ui, boxX + 20.0f, boxY + 3.0f, kDim);
        } else {
            ui.AddText(boxX + 20.0f, boxY + 3.0f, std::to_string(level), icons::LevelColor(level), 1);
        }
    }

    void DrawButton(UiDrawList& ui, const DirectX::XMMATRIX& viewProj, float w, float h, int index,
                    const DirectX::XMFLOAT3& center, bool ok) {
        if (!ok) return;
        DirectX::XMFLOAT2 c{};
        if (!WorldToScreen(viewProj, center, w, h, c)) return;
        c = {Round(c.x), Round(c.y)};

        const ButtonState state = GameWorld::Panel().StateOf(index);
        const std::string label = index < 10 ? "0" + std::to_string(index) : std::to_string(index);
        UiColor color = kText;
        UiColor border = kFrame;
        bool padlock = false;

        switch (state) {
            case ButtonState::Locked:
                color = kDim;
                padlock = true;
                break;
            case ButtonState::Done:
                color = kDone;
                border = kDone;
                break;
            case ButtonState::Running:
                // En curso: marco naranja fijo y texto que parpadea rapido.
                border = kAccent;
                color = Blink(m_time, 0.3f, 0.15f) ? kAccent : kText;
                break;
            case ButtonState::Ready: {
                const bool on = Blink(m_time, 0.9f, 0.6f);
                border = on ? kAccent : kFrame;
                // "este es el que toca", alrededor de la bolita.
                if (on) Brackets(ui, c.x - 9.0f, c.y - 9.0f, 19.0f, 19.0f, kAccent);
                break;
            }
        }

        // El candado ocupa su ancho mas un pixel de aire, porque en Godot era
        // un caracter mas de la cadena y aqui se dibuja aparte.
        const float textWidth = static_cast<float>(MeasureTextWidth(label, 1));
        const float labelWidth =
            padlock ? textWidth + static_cast<float>(icons::kPadlockWidth) + 1.0f : textWidth;
        const float boxW = labelWidth + 6.0f;
        const float boxH = 11.0f;
        const float boxX = Round(c.x - boxW * 0.5f);
        // Nunca por encima del borde de arriba: en Godot el tope es el de la
        // franja, y aqui, a pantalla completa, es el de la pantalla.
        const float boxY = std::max(c.y - 23.0f, 7.0f);

        ui.AddRect(UiRect{boxX, boxY, boxW, boxH}, kFill);
        Frame(ui, boxX, boxY, boxW, boxH, border);

        float textX = boxX + 3.0f;
        if (padlock) {
            icons::DrawPadlock(ui, textX, boxY + 2.0f, color);
            textX += static_cast<float>(icons::kPadlockWidth) + 1.0f;
        }
        ui.AddText(textX, boxY + 2.0f, label, color, 1);
    }

    float m_time = 0.0f;
    bool m_scanned = false;
    float m_boot = 0.0f;
    float m_typed = 0.0f;
    float m_shown[3]{};
    std::string m_status;
    LeverAnchors m_levers[kLeverCount];
    DirectX::XMFLOAT3 m_buttons[3]{};
    bool m_buttonsOk[3]{false, false, false};
};

STRACE_REGISTER_SCRIPT(PanelHud)

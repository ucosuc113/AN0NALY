#include "SplitView.h"
#include "SafeArea.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Rendering/SceneViews.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiService.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace strace;

namespace anomaly {

namespace {

// El marcador de la camara de la franja. Es hijo de la vista "Panel" desde la
// conversion de Godot, y ahi tiene que seguir: su rotacion -mirando hacia abajo
// y rolada- es lo que pone el lado largo del panel en horizontal, y es dato de
// escena, no una constante de aqui.
constexpr const char* kPaneCameraPath = "CameraViews/Panel/PaneCamera";

// Los @export del original.
constexpr float kRatio = 0.35f;       // fraccion del alto para la franja
constexpr float kOpenSeconds = 0.45f; // lo que tarda la linea en abrirse
constexpr const char* kLabel = "CONTROL PANEL";

const UiColor kLine{0.30f, 0.30f, 0.33f, 1.0f};
const UiColor kLabelColor{0.50f, 0.50f, 0.53f, 1.0f};
const UiColor kAccent{1.0f, 0.52f, 0.14f, 1.0f};
const UiColor kBlack{0.0f, 0.0f, 0.0f, 1.0f};

struct State {
    SceneViewId view = kNoSceneView;
    const GameObject* camera = nullptr;
    bool open = false;
    float openT = 0.0f;
    // El tamano con el que se creo la vista. Si la resolucion del juego cambia
    // -el desplegable del panel Juego- hay que rehacerla, o la franja se
    // estiraria: un pixel dibujado dejaria de ser un pixel de pantalla, que es
    // justo lo que este juego no puede permitirse.
    int width = 0;
    int height = 0;
};

State& Get() {
    static State state;
    return state;
}

int PaneHeightFor(float screenHeight) {
    return static_cast<int>(std::lround(screenHeight * kRatio));
}

// La vista, del tamano que le toca a la franja. Se rehace si la resolucion
// cambio.
void EnsureView(State& state) {
    const int w = static_cast<int>(UiService::Width());
    const int h = PaneHeightFor(UiService::Height());
    if (w <= 0 || h <= 0) return;
    if (state.view != kNoSceneView && state.width == w && state.height == h) return;

    state.view = SceneViews::Create("PanelPane", w, h);
    state.width = w;
    state.height = h;
}

} // namespace

void SplitView::Install(GameObject* owner) {
    (void)owner;
    State& state = Get();
    state.open = false;
    state.openT = 0.0f;
    state.view = kNoSceneView;
    state.width = 0;
    state.height = 0;

    state.camera = FindByPath(SceneService::Roots(), kPaneCameraPath);
    if (!state.camera) {
        Log::Warn(L"[m4] no hay camara de franja en CameraViews/Panel/PaneCamera: la vista del "
                  L"panel se queda a pantalla completa");
        return;
    }
    if (!state.camera->camera.has_value()) {
        // Se avisa en vez de arreglarlo aqui: el marcador necesita un
        // componente de camara en la ESCENA, con su campo de vision, y ponerlo
        // desde el codigo lo escondería del Editor - que es donde se ajusta.
        Log::Error(L"[m4] CameraViews/Panel/PaneCamera no tiene componente de camara");
        state.camera = nullptr;
        return;
    }
    Log::Info(L"[m4] pantalla partida lista");
}

bool SplitView::Ready() { return Get().camera != nullptr; }

void SplitView::Open() {
    State& state = Get();
    if (!state.camera || state.open) return;
    state.open = true;
    state.openT = 0.0f;
    EnsureView(state);
    SceneViews::Show(state.view, state.camera);
    Log::Info(L"[m4] franja del panel abierta");
}

void SplitView::Close() {
    State& state = Get();
    if (!state.open) return;
    state.open = false;
    state.openT = 0.0f;
    SceneViews::Hide(state.view);
}

bool SplitView::IsOpen() { return Get().open; }

const GameObject* SplitView::PaneCamera() { return Get().camera; }

float SplitView::PaneHeight() { return static_cast<float>(PaneHeightFor(UiService::Height())); }

// La franja sube desde abajo al abrirse, con salida suave.
float SplitView::SlideOffset() {
    const float left = 1.0f - std::clamp(Get().openT, 0.0f, 1.0f);
    return std::floor(PaneHeight() * left * left * left);
}

// Apoyada en el borde de abajo DE LO QUE SE VE: pegada al de la imagen, las
// ultimas filas del panel quedaban fuera de la pantalla. El tamano no cambia, asi
// que la proyeccion de las etiquetas y el picking siguen solos a PaneTop.
float SplitView::PaneTop() { return SafeArea::Get().bottom - PaneHeight(); }

bool SplitView::CursorInPane(float y) {
    const State& state = Get();
    // Solo cuando la franja esta ENTERA. Durante la apertura la linea todavia
    // se esta abriendo y lo que hay debajo es medio panel: aceptar clics ahi
    // seria dejar tocar algo que el jugador no termina de ver.
    if (!state.open || state.openT < 1.0f) return false;
    return y >= PaneTop();
}

void SplitView::Draw(UiDrawList& ui, float deltaSeconds) {
    State& state = Get();
    if (!state.open) return;

    EnsureView(state);
    if (state.view != kNoSceneView) SceneViews::Show(state.view, state.camera);

    if (state.openT < 1.0f) {
        state.openT = std::min(state.openT + deltaSeconds / kOpenSeconds, 1.0f);
    }

    const float w = UiService::Width();
    const float top = PaneTop();
    const float paneH = PaneHeight();

    // LA FRANJA. Sin textura todavia -el primer frame, antes de que el host la
    // haya dibujado- se pinta negra: es mejor un hueco negro que la memoria de
    // la textura sin estrenar.
    const TextureHandle pane = SceneViews::Texture(state.view);
    if (pane != TextureHandle::None) {
        ui.AddTexturedRect(pane, UiRect{0.0f, top + SlideOffset(), w, paneH});
    } else {
        ui.AddRect(UiRect{0.0f, top, w, paneH}, kBlack);
    }

    // Lo que queda por debajo se recorta, pero con una escala no exacta puede
    // asomar media fila de la sala.
    const SafeArea safe = SafeArea::Get();
    const float below = safe.bottom + SlideOffset();
    if (below < UiService::Height()) ui.AddRect(UiRect{0.0f, below, w, UiService::Height() - below}, kBlack);

    // La banda negra y la linea que se abre desde el CENTRO. El ancho se
    // redondea a par para que crezca igual por los dos lados: con impar, la
    // linea avanza un pixel antes por un lado y se nota a esta resolucion.
    ui.AddRect(UiRect{0.0f, top - 2.0f, w, 3.0f}, kBlack);
    const float lineW = std::floor(w * state.openT / 2.0f) * 2.0f;
    if (lineW > 0.0f) {
        ui.AddRect(UiRect{(w - lineW) * 0.5f, top - 1.0f, lineW, 1.0f}, kLine);
    }

    // Lo de encima entra cuando la linea ya va por la mitad, como en el
    // original: si todo apareciera a la vez, la apertura no se leeria como una
    // apertura.
    const float reveal = std::clamp((state.openT - 0.4f) / 0.6f, 0.0f, 1.0f);
    if (reveal <= 0.0f) return;

    // Puntas naranjas en los extremos de la linea.
    ui.AddRect(UiRect{safe.left, top - 1.0f, 8.0f, 1.0f}, kAccent);
    ui.AddRect(UiRect{safe.right - 8.0f, top - 1.0f, 8.0f, 1.0f}, kAccent);

    // La pestana con la etiqueta, montada sobre la linea.
    const float textW = static_cast<float>(MeasureTextWidth(kLabel, 1));
    const float tabX = std::floor((w - textW) * 0.5f) - 7.0f;
    // Entera por encima de la linea: debajo va la pantalla de estado de la
    // consola.
    const float tabY = top - 11.0f;
    const float tabW = textW + 14.0f;
    const float tabH = 11.0f;
    ui.AddRect(UiRect{tabX, tabY, tabW, tabH}, kBlack);
    ui.AddRect(UiRect{tabX, tabY, tabW, 1.0f}, kLine);
    ui.AddRect(UiRect{tabX, tabY + tabH - 1.0f, tabW, 1.0f}, kLine);
    ui.AddRect(UiRect{tabX, tabY, 1.0f, tabH}, kLine);
    ui.AddRect(UiRect{tabX + tabW - 1.0f, tabY, 1.0f, tabH}, kLine);
    // Marcas naranjas a los lados de la pestana.
    ui.AddRect(UiRect{tabX - 5.0f, top - 1.0f, 3.0f, 1.0f}, kAccent);
    ui.AddRect(UiRect{tabX + tabW + 2.0f, top - 1.0f, 3.0f, 1.0f}, kAccent);
    ui.AddText(std::floor((w - textW) * 0.5f), tabY + 2.0f, kLabel, kLabelColor);

    // Esquinas de visor en la franja. Son lo que dice que eso es una CAMARA y
    // no una ventana: el mismo lenguaje que un visor de camara de vigilancia.
    const float rx = safe.left + 3.0f;
    const float ry = top + 4.0f;
    const float rw = safe.right - safe.left - 6.0f;
    const float rh = safe.bottom - ry - 3.0f;
    constexpr float kArm = 5.0f;
    const float xs[2] = {rx, rx + rw - 1.0f};
    const float ys[2] = {ry, ry + rh - 1.0f};
    for (int cx = 0; cx < 2; ++cx) {
        for (int cy = 0; cy < 2; ++cy) {
            const float x = xs[cx];
            const float y = ys[cy];
            const float armX = cx == 0 ? x : x - kArm + 1.0f;
            const float armY = cy == 0 ? y : y - kArm + 1.0f;
            ui.AddRect(UiRect{armX, y, kArm, 1.0f}, kAccent);
            ui.AddRect(UiRect{x, armY, 1.0f, kArm}, kAccent);
        }
    }
}

} // namespace anomaly

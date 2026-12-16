#include "../Services/ViewTravel.h"
#include "MonitorScreen.h"
#include "Engine/Scene/SceneTransform.h"
#include "../Services/Views.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"

#include "../Services/Sfx.h"

#include "../Services/MeshPoints.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Text.h"
#include "Engine/UI/PixelFont.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace strace;

namespace anomaly {

namespace {

// Cuantas veces por segundo se mueve lo que parpadea. Ver la cabecera.
constexpr float kAnimHz = 15.0f;

// Cuanto dura el arranque, y en que momento la barra llega al final.
constexpr float kBootSeconds = 1.9f;
constexpr float kBootBarSeconds = 1.5f;

// Un hash entero, para el ruido del NO SIGNAL.
//
// Se escribe a mano en vez de usar <random> por una razon concreta: el ruido
// tiene que ser el MISMO mientras el reloj de animacion no salte. Con un
// generador con estado, cada frame daria un ruido distinto y el panel herviria
// a 60 aunque el resto de la pantalla vaya a 15.
uint32_t Hash(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 73856093u ^ b * 19349663u ^ c * 83492791u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}

} // namespace

const UiColor MonitorScreen::kBg = UiColor::Rgb(0.0f, 0.0f, 0.0f);
const UiColor MonitorScreen::kFrame = UiColor::Rgb(0.55f, 0.5f, 0.85f);
const UiColor MonitorScreen::kTitle = UiColor::Rgb(0.72f, 0.68f, 0.95f);
const UiColor MonitorScreen::kValue = UiColor::Rgb(0.96f, 0.95f, 0.92f);
const UiColor MonitorScreen::kDim = UiColor::Rgb(0.42f, 0.42f, 0.48f);
const UiColor MonitorScreen::kAccent = UiColor::Rgb(1.0f, 0.52f, 0.14f);
const UiColor MonitorScreen::kWarn = UiColor::Rgb(1.0f, 0.25f, 0.2f);
const UiColor MonitorScreen::kOk = UiColor::Rgb(0.45f, 1.0f, 0.55f);
const UiColor MonitorScreen::kLateral = UiColor::Rgb(0.35f, 0.68f, 1.0f);
const UiColor MonitorScreen::kDiagonal = UiColor::Rgb(0.78f, 0.45f, 1.0f);
const UiColor MonitorScreen::kHot = UiColor::Rgb(1.0f, 0.3f, 0.25f);
const UiColor MonitorScreen::kCool = UiColor::Rgb(0.35f, 0.95f, 1.0f);

int MonitorScreen::ScreenSubmesh() const { return ScreenQuadSubmesh(*gameObject); }

void MonitorScreen::OnStart() {
    m_screen = Screens::Create(ScreenName(), Width(), Height());
    if (m_screen == kNoScreen) return;
    Screens::SetClearColor(m_screen, kBg);

    // El cristal de la malla, no la malla entera: un monitor es la carcasa y
    // dentro un quad de dos triangulos (ver Services/MeshPoints.h).
    m_submesh = ScreenSubmesh();
    if (m_submesh < 0) {
        Log::Warn(L"[r2] " + Utf8ToWide(ScreenName()) +
                  L": no se encontro el cristal en la malla; la pantalla va a la malla entera");
    }
    Screens::Show(m_screen, gameObject, m_submesh);

    // APAGADA. La enciende la secuencia de la fase 1, una tras otra y con
    // 0,45 s entre medio - ese escalonado es la mitad del efecto de la sala
    // despertando, y se pierde entero si cada monitor se enciende solo.
    Monitors::Register(gameObject, this);
    if (IsMain()) {
        GameWorld::Register(gameObject, this);
        m_mainViewPending = true; // la camara del juego puede no existir aun
    }
}

void MonitorScreen::OnDestroy() {
    if (IsMain()) GameWorld::Unregister(gameObject);
    Monitors::Unregister(gameObject);
    Screens::Hide(gameObject);
}


void MonitorScreen::PowerOn() {
    // Se RECLAMA el cristal al encender, aunque ya se hubiera colgado en
    // OnStart.
    //
    // Un objeto solo puede llevar una pantalla, asi que cualquiera que llame a
    // `Screens::Show` sobre este monitor se queda con su cristal y lo deja
    // apagado para el resto de la partida, sin un solo error en ningun lado -
    // el monitor sigue dibujando en su textura, simplemente esa textura ya no
    // esta puesta en ninguna parte. Es de las averias mas dificiles de ver
    // mirando, porque lo que se ve es un monitor apagado, que es un estado
    // legitimo.
    //
    // Hoy el unico que lo hace es `M4Check`, que toma prestado un monitor
    // durante los primeros frames para su carta de ajuste porque no queda
    // ninguno libre con cristal. Pero esto no esta puesto para esa prueba: esta
    // puesto porque encenderse es exactamente el momento en que un monitor
    // tiene que asegurarse de que se le va a ver.
    //
    // Al encender y no cada frame: cada frame seria pelearse por el cristal con
    // quien lo tenga, y dos que se lo disputan parpadean. Asi hay un dueno por
    // vez, y el ultimo en encenderse gana - que es lo que uno esperaria.
    Screens::Show(m_screen, gameObject, m_submesh);
    Sfx::Play("monitor_on", 0.0f, Sfx::Rand(0.95f, 1.05f));

    m_state = State::Boot;
    m_bootT = 0.0f;
}

void MonitorScreen::PowerOff() {
    m_state = State::Off;
    // Una partida nueva empieza con las pantallas sanas: `AllOff` es lo que la
    // direccion llama al arrancar, y el fallo es de la partida anterior.
    m_failed = false;
    m_glitch = 0.0f;
}

float MonitorScreen::AnimTime() const { return std::floor(m_time * kAnimHz) / kAnimHz; }

bool MonitorScreen::InteractEnabled() const {
    return IsMain() && !Views::Cinematic() && Views::Current() == "Room" && Views::Has(ScreenName());
}

void MonitorScreen::OnClicked(const RaycastHit&) {
    if (InteractEnabled()) view_travel::Go(ScreenName());
}

// De frente y a la distancia en que cada pixel de la pantalla es un pixel del
// juego (180 filas), 8 pixeles subida para dejar sitio a la barra BACK.
void MonitorScreen::RegisterMainView() {
    const GameObject* camera = FindActiveCamera(SceneService::Roots());
    SurfacePlane plane;
    if (!camera || !camera->camera || m_submesh < 0 || !SubmeshPlaneWorld(*gameObject, m_submesh, plane)) return;
    m_mainViewPending = false;

    const DirectX::XMMATRIX world = ComputeWorldMatrix(*camera);
    DirectX::XMFLOAT3 cam;
    DirectX::XMStoreFloat3(&cam, world.r[3]);
    const DirectX::XMFLOAT3 c = plane.center, u = plane.up;
    DirectX::XMFLOAT3 n = plane.normal;
    if (n.x * (cam.x - c.x) + n.y * (cam.y - c.y) + n.z * (cam.z - c.z) < 0.0f) n = {-n.x, -n.y, -n.z};

    const float tanHalf = std::tan(camera->camera->fovYDegrees * 0.5f * 3.14159265f / 180.0f);
    const float dist = 180.0f * plane.width / (static_cast<float>(Width()) * 2.0f * tanHalf);
    const float raise = 8.0f * plane.width / static_cast<float>(Width());
    const DirectX::XMFLOAT3 eye{c.x + n.x * dist - u.x * raise, c.y + n.y * dist - u.y * raise,
                                c.z + n.z * dist - u.z * raise};
    Views::Register(ScreenName(), eye, {eye.x - n.x, eye.y - n.y, eye.z - n.z}, "Room");
}

void MonitorScreen::OnUpdate(float deltaTime) {
    if (m_mainViewPending) RegisterMainView();
    if (m_state == State::Off) return;
    if (m_screen == kNoScreen) return;

    m_time += deltaTime;
    if (m_state == State::Boot) {
        m_bootT += deltaTime;
        if (m_bootT >= kBootSeconds) m_state = State::Live;
    }

    if (m_glitch > 0.0f) m_glitch = std::max(m_glitch - deltaTime * 1.2f, 0.0f);

    UiDrawList& ui = Screens::Frame(m_screen);
    if (m_state == State::Boot) {
        DrawBoot(ui);
    } else if (m_failed) {
        DrawError(ui);
    } else {
        DrawLive(ui);
    }
    if (m_glitch > 0.0f) DrawGlitch(ui);
}

// Sin datos: estatica roja, un marco que late y un volcado de codigos que no
// termina. El original la redibuja a ~15 cuadros por segundo y cada cuadro con
// azar nuevo; aqui el azar sale de una semilla por CUADRO DE ANIMACION
// (`AnimTime`), que da lo mismo a la vista y no tiembla a 140 fps.
void MonitorScreen::DrawError(UiDrawList& ui) {
    const int w = Width();
    const int h = Height();
    const float t = AnimTime();
    unsigned seed = static_cast<unsigned>(t * 15.0f) * 2654435761u + static_cast<unsigned>(w);
    auto rnd = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 8;
    };
    for (int i = 0; i < 60; ++i) {
        const float a = 0.05f + 0.25f * static_cast<float>(rnd() % 1000) / 1000.0f;
        ui.AddRect(UiRect{static_cast<float>(rnd() % std::max(w, 1)), static_cast<float>(rnd() % std::max(h, 1)),
                          static_cast<float>(1 + rnd() % 4), 1.0f},
                   UiColor{kWarn.r, kWarn.g, kWarn.b, a});
    }
    const bool on = std::fmod(m_time, 0.8f) < 0.5f;
    const UiColor red = on ? kWarn : UiColor{kWarn.r, kWarn.g, kWarn.b, 0.35f};
    Frame(ui, ScreenRect{3, 3, w - 6, h - 6}, red);
    Frame(ui, ScreenRect{5, 5, w - 10, h - 10}, UiColor{kWarn.r, kWarn.g, kWarn.b, 0.3f});
    const int y = h / 2 - 22;
    WarningCentered(ui, "SYSTEM FAILURE", y, red);
    TextCentered(ui, "ERROR", y + 10, red, 2);
    TextCentered(ui, std::string(BootTitle()) + " // NO DATA", y + 28, kValue);
    // Codigos que cambian solos, tres por segundo.
    const unsigned tick = static_cast<unsigned>(m_time * 3.0f);
    unsigned code = 2166136261u;
    for (const char* c = BootTitle(); *c; ++c) code = (code ^ static_cast<unsigned char>(*c)) * 16777619u;
    code = ((code ^ tick) * 16777619u) & 0xFFFFu;
    char buf[40];
    std::snprintf(buf, sizeof buf, "ERR 0x%04X  CORE BREACH", code);
    TextCentered(ui, buf, y + 38, kDim);
    if (static_cast<int>(m_time * 2.0f) % 2 == 0) TextCentered(ui, "_", y + 46, kWarn);
}

// La interferencia de la onda expansiva: franjas horizontales corridas, de los
// colores de la pantalla, que se apagan solas en menos de un segundo.
void MonitorScreen::DrawGlitch(UiDrawList& ui) {
    const float w = static_cast<float>(Width());
    const int h = Height();
    const UiColor colors[] = {kWarn, kTitle, kValue, kBg, kBg};
    unsigned seed = static_cast<unsigned>(m_time * 60.0f) * 2246822519u + 7u;
    auto rnd = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 8;
    };
    const int bands = static_cast<int>(4.0f + 16.0f * m_glitch);
    for (int i = 0; i < bands; ++i) {
        const float y = static_cast<float>(rnd() % std::max(h, 1));
        const float band = static_cast<float>(1 + rnd() % static_cast<unsigned>(2.0f + 8.0f * m_glitch));
        const float shift = (static_cast<float>(rnd() % 2000) / 1000.0f - 1.0f) * 16.0f * m_glitch;
        UiColor c = colors[rnd() % 5];
        c.a = 0.3f + 0.55f * static_cast<float>(rnd() % 1000) / 1000.0f;
        ui.AddRect(UiRect{shift, y, w, band}, c);
    }
    if (m_glitch > 0.6f && rnd() % 10 < 4) ui.AddRect(UiRect{0.0f, 0.0f, w, static_cast<float>(h)}, UiColor{1.0f, 1.0f, 1.0f, 0.12f});
}

void MonitorScreen::DrawBoot(UiDrawList& ui) {
    const int w = Width();
    const int h = Height();
    const int y = h / 2 - 12;

    TextCentered(ui, std::string("AN0MALY // ") + BootTitle(), y, kTitle);

    const int dotCount = std::clamp(static_cast<int>(m_bootT * 8.0f), 0, 8);
    std::string dots(static_cast<size_t>(dotCount), '.');
    dots.resize(8, ' ');
    TextCentered(ui, "LINK " + dots, y + 11, kDim);

    const int bw = std::min(w - 40, 120);
    const int bx = (w - bw) / 2;
    Frame(ui, ScreenRect{bx, y + 22, bw, 5}, kFrame);
    const int fill =
        static_cast<int>((bw - 2) * std::clamp(m_bootT / kBootBarSeconds, 0.0f, 1.0f));
    if (fill > 0) {
        ui.AddRect(UiRect{static_cast<float>(bx + 1), static_cast<float>(y + 23),
                          static_cast<float>(fill), 3.0f},
                   kFrame);
    }
    if (m_bootT > kBootBarSeconds) TextCentered(ui, "OK", y + 30, kOk);
}

// --- Ayudas de dibujo -------------------------------------------------------

void MonitorScreen::Text(UiDrawList& ui, const std::string& text, int x, int y, const UiColor& color,
                         int scale) const {
    ui.AddText(static_cast<float>(x), static_cast<float>(y), text, color, scale);
}

int MonitorScreen::TextWidth(const std::string& text, int scale) const {
    return MeasureTextWidth(text, scale);
}

void MonitorScreen::TextCentered(UiDrawList& ui, const std::string& text, int y, const UiColor& color,
                                 int scale) const {
    Text(ui, text, (Width() - TextWidth(text, scale)) / 2, y, color, scale);
}

void MonitorScreen::TextRight(UiDrawList& ui, const std::string& text, int right, int y,
                              const UiColor& color, int scale) const {
    Text(ui, text, right - TextWidth(text, scale), y, color, scale);
}

void MonitorScreen::Frame(UiDrawList& ui, const ScreenRect& r, const UiColor& color) const {
    const float x = static_cast<float>(r.x);
    const float y = static_cast<float>(r.y);
    const float w = static_cast<float>(r.w);
    const float h = static_cast<float>(r.h);
    ui.AddRect(UiRect{x, y, w, 1.0f}, color);
    ui.AddRect(UiRect{x, y + h - 1.0f, w, 1.0f}, color);
    ui.AddRect(UiRect{x, y, 1.0f, h}, color);
    ui.AddRect(UiRect{x + w - 1.0f, y, 1.0f, h}, color);
}

ScreenRect MonitorScreen::PanelBox(UiDrawList& ui, const ScreenRect& r, const std::string& title) const {
    return PanelBox(ui, r, title, kFrame);
}

ScreenRect MonitorScreen::PanelBox(UiDrawList& ui, const ScreenRect& r, const std::string& title,
                                   const UiColor& frameColor) const {
    Frame(ui, r, frameColor);
    if (title.empty()) return ScreenRect{r.x + 3, r.y + 3, r.w - 6, r.h - 6};
    Text(ui, title, r.x + 3, r.y + 2, kTitle);
    return ScreenRect{r.x + 3, r.y + 11, r.w - 6, r.h - 13};
}

void MonitorScreen::WarningCentered(UiDrawList& ui, const std::string& text, int y,
                                    const UiColor& color) const {
    // Siete de ancho por cinco de alto, la misma silueta que el cartel de
    // `AlertOverlay`: el jugador ya la aprendio ahi, y dos triangulos distintos
    // para lo mismo se leen como dos avisos distintos. El hueco de la
    // admiracion va en el color de fondo de la pantalla.
    constexpr int kSign = 7;
    constexpr int kGap = 4;
    const int tw = TextWidth(text);
    const int total = kSign + kGap + tw + kGap + kSign;
    const int x = (Width() - total) / 2;
    auto sign = [&](int sx) {
        const float fx = static_cast<float>(sx);
        const float fy = static_cast<float>(y + 1);
        ui.AddRect(UiRect{fx + 3.0f, fy, 1.0f, 1.0f}, color);
        ui.AddRect(UiRect{fx + 2.0f, fy + 1.0f, 3.0f, 1.0f}, color);
        ui.AddRect(UiRect{fx + 1.0f, fy + 2.0f, 2.0f, 1.0f}, color);
        ui.AddRect(UiRect{fx + 4.0f, fy + 2.0f, 2.0f, 1.0f}, color);
        ui.AddRect(UiRect{fx, fy + 3.0f, 2.0f, 1.0f}, color);
        ui.AddRect(UiRect{fx + 5.0f, fy + 3.0f, 2.0f, 1.0f}, color);
        ui.AddRect(UiRect{fx, fy + 4.0f, 7.0f, 1.0f}, color);
        ui.AddRect(UiRect{fx + 3.0f, fy + 2.0f, 1.0f, 1.0f}, kBg);
    };
    sign(x);
    Text(ui, text, x + kSign + kGap, y, color);
    sign(x + kSign + kGap + tw + kGap);
}

void MonitorScreen::Row(UiDrawList& ui, const std::string& label, const std::string& value, int x, int y,
                        int width) const {
    Row(ui, label, value, x, y, width, kValue);
}

void MonitorScreen::Row(UiDrawList& ui, const std::string& label, const std::string& value, int x, int y,
                        int width, const UiColor& color) const {
    Text(ui, label, x, y, kDim);
    TextRight(ui, value, x + width, y, color);
}

void MonitorScreen::Circle(UiDrawList& ui, float cx, float cy, float radius,
                           const UiColor& color) const {
    constexpr int kSegments = 16;
    constexpr float kTau = 6.28318530717958647692f;
    float px = cx + radius;
    float py = cy;
    for (int i = 1; i <= kSegments; ++i) {
        const float a = kTau * static_cast<float>(i) / static_cast<float>(kSegments);
        const float x = cx + std::cos(a) * radius;
        const float y = cy + std::sin(a) * radius;
        ui.AddLine(std::floor(px + 0.5f), std::floor(py + 0.5f), std::floor(x + 0.5f),
                   std::floor(y + 0.5f), color, 1.0f);
        px = x;
        py = y;
    }
}

void MonitorScreen::Ellipse(UiDrawList& ui, float cx, float cy, float rx, float ry,
                            const UiColor& color) const {
    // Cuarenta y ocho segmentos, los mismos que el original. Con dieciseis -los
    // de `Circle`- el escudo de 36x24 se le nota el poligono, porque su radio
    // horizontal es el doble que el de cualquier circulo de estas pantallas.
    constexpr int kSegments = 48;
    constexpr float kTau = 6.28318530717958647692f;
    float px = cx + rx;
    float py = cy;
    for (int i = 1; i <= kSegments; ++i) {
        const float a = kTau * static_cast<float>(i) / static_cast<float>(kSegments);
        const float x = cx + std::cos(a) * rx;
        const float y = cy + std::sin(a) * ry;
        ui.AddLine(std::floor(px + 0.5f), std::floor(py + 0.5f), std::floor(x + 0.5f),
                   std::floor(y + 0.5f), color, 1.0f);
        px = x;
        py = y;
    }
}

void MonitorScreen::EllipseDashed(UiDrawList& ui, float cx, float cy, float rx, float ry,
                                  const UiColor& color) const {
    constexpr int kDots = 24;
    constexpr float kTau = 6.28318530717958647692f;
    for (int i = 0; i < kDots; ++i) {
        const float a = kTau * static_cast<float>(i) / static_cast<float>(kDots);
        ui.AddRect(UiRect{std::floor(cx + std::cos(a) * rx + 0.5f),
                          std::floor(cy + std::sin(a) * ry + 0.5f), 1.0f, 1.0f},
                   color);
    }
}

void MonitorScreen::Line(UiDrawList& ui, float x0, float y0, float x1, float y1,
                         const UiColor& color) const {
    ui.AddLine(std::floor(x0 + 0.5f), std::floor(y0 + 0.5f), std::floor(x1 + 0.5f),
               std::floor(y1 + 0.5f), color, 1.0f);
}

void MonitorScreen::NoSignal(UiDrawList& ui, const ScreenRect& r) const {
    if (r.w <= 0 || r.h <= 0) return;

    const uint32_t seed = static_cast<uint32_t>(AnimTime() * 12.0f);
    const UiColor noise = kDim.WithAlpha(0.6f);
    for (uint32_t i = 0; i < 40; ++i) {
        const uint32_t h = Hash(seed, i, static_cast<uint32_t>(r.x));
        const float px = static_cast<float>(r.x + static_cast<int>(h % static_cast<uint32_t>(r.w)));
        const float py = static_cast<float>(r.y + static_cast<int>((h >> 8) % static_cast<uint32_t>(r.h)));
        ui.AddRect(UiRect{px, py, 1.0f, 1.0f}, noise);
    }

    if (std::fmod(AnimTime(), 1.2f) >= 0.85f) return;
    const std::string text = "NO SIGNAL";
    const int tw = TextWidth(text);
    const int cx = r.x + (r.w - tw) / 2;
    const int cy = r.y + (r.h - 7) / 2;
    // El recuadro de fondo: sin el, el ruido pasa por entre las letras y el
    // aviso deja de leerse, que es justo lo contrario de lo que existe para.
    ui.AddRect(UiRect{static_cast<float>(cx - 2), static_cast<float>(cy - 2),
                      static_cast<float>(tw + 4), 11.0f},
               kBg);
    Text(ui, text, cx, cy, UiColor{kWarn.r * 0.8f, kWarn.g * 0.8f, kWarn.b * 0.8f, kWarn.a});
}

std::string MonitorScreen::Short(float value) {
    struct Unit {
        float scale;
        const char* suffix;
    };
    static const Unit kUnits[] = {{1e12f, "T"}, {1e9f, "G"}, {1e6f, "M"}, {1e4f, "K"}};

    char buffer[32];
    const float magnitude = std::fabs(value);
    for (const Unit& unit : kUnits) {
        if (magnitude < unit.scale) continue;
        const float scaled = value / unit.scale;
        if (std::fabs(scaled) < 100.0f) {
            std::snprintf(buffer, sizeof(buffer), "%.1f%s", static_cast<double>(scaled), unit.suffix);
        } else {
            std::snprintf(buffer, sizeof(buffer), "%d%s",
                          static_cast<int>(std::lround(scaled)), unit.suffix);
        }
        return buffer;
    }
    std::snprintf(buffer, sizeof(buffer), "%d", static_cast<int>(std::lround(value)));
    return buffer;
}

std::string MonitorScreen::Int(float value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%d", static_cast<int>(value));
    return buffer;
}

std::string MonitorScreen::Percent(float value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.0f%%", static_cast<double>(value));
    return buffer;
}

} // namespace anomaly

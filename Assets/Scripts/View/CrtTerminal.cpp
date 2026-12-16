// El monitor CRT, que es el menu del juego. Port de `crt_monitor.gd`,
// `crt_terminal.gd` y `look_illusion.gd`.
//
//   encendido -> BOOT escrito a maquina -> INITIALIZE SYSTEMS -> apagado ->
//   "levantar la mirada" -> menu principal (View/MainMenu)
//   SETTINGS / ENDINGS -> "bajar la mirada" -> la pagina -> BACK -> arriba
//
// LA CAMARA NO SE MUEVE: se mueve el MONITOR con la transformacion inversa de
// la cabeza girando sobre el cuello. Se ve igual, y el resto de la escena no
// se entera. Con el monitor fuera de cuadro su raiz se apaga (`active=false`):
// no tapa la sala ni ataja clics. Los scripts siguen corriendo apagados porque
// el motor solo mira `active` al arrancar el Play.
//
// SE SALTA CON EL MENU (`GameFlow::Wanted`): la suite y los guiones de
// desarrollo quieren la sala desde el primer frame, asi que el monitor se
// apaga y no arranca nada.
//
// LA SUBMALLA 0, QUE AQUI ES LA MALLA ENTERA, Y NO -1: con -1 `MeasureUvMap` no
// mide la UV, y las del panel son un parche del atlas del modelo.

#include "../Services/GameWorld.h"
#include "../Services/GameFlow.h"
#include "../Services/MeshPoints.h"
#include "../Services/Settings.h"
#include "../Services/Sfx.h"

#include "../Data/SettingsTabs.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/GameTime.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Input/InputService.h"
#include "Engine/Rendering/Material.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/Text.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/Screens.h"
#include "Engine/UI/UiDrawList.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

using namespace strace;
using namespace anomaly;
using anomaly::settings_ui::Row;
using anomaly::settings_ui::Tab;
using anomaly::settings_ui::kTabs;
using anomaly::settings_ui::kTabCount;

namespace {

// La maqueta del original. 1 texel = 1 pixel de la escena.
constexpr int kWidth = 180;
constexpr int kHeight = 136;
// Lo que el vidrio ocupa en la escena a 180 filas (el `auto_screen_size` del
// original): con la textura de este tamano cada texel cae en un pixel. La
// maqueta de 180x136 va centrada y el resto es el mismo fondo.
// Medio ancho / alto del panel y z local del borde del vidrio (de la malla).
constexpr float kHalfW = 1.3122f;
constexpr float kHalfH = 0.9867f;
constexpr float kPlaneZ = -0.8752f;
constexpr int kMarginX = 8;
constexpr int kMarginY = 8;
constexpr int kLineH = 9;
// Columnas por linea: los estados ("OK", "ARMED") se alinean a la derecha aqui.
constexpr int kCols = 27;

constexpr const char* kInitializeText = "INITIALIZE SYSTEMS";

// AN0MALY con cero y no con el simbolo de conjunto vacio: la fuente del motor
// son los 95 glifos ASCII y el original dibuja un glifo propio. Es la misma
// sustitucion que ya hacen los cuatro monitores, asi que al menos es
// consistente - y el dia que la fuente crezca, se cambia en los cinco sitios.
constexpr const char* kTitle = "AN0MALY";

// Fosforo ambar: combina con el disco caliente del agujero negro.
const UiColor kPhosphor = UiColor::Rgb(1.0f, 0.66f, 0.12f);
const UiColor kBackground = UiColor::Rgb(0.015f, 0.008f, 0.0f);

UiColor Darken(const UiColor& c, float amount) {
    const float k = 1.0f - amount;
    return UiColor{c.r * k, c.g * k, c.b * k, c.a};
}

UiColor TowardWhite(const UiColor& c, float t) {
    return UiColor{c.r + (1.0f - c.r) * t, c.g + (1.0f - c.g) * t, c.b + (1.0f - c.b) * t, c.a};
}

// Los tres tonos del fosforo: tenue, normal, y el brillante de los "OK".
UiColor Tone(int tone) {
    if (tone == 0) return Darken(kPhosphor, 0.45f);
    if (tone == 2) return TowardWhite(kPhosphor, 0.45f);
    return kPhosphor;
}

// Un paso del arranque.
//
//   L = linea nueva          A = anadir a la ultima
//   R = reemplazar la ultima S = rellenar con puntos y un estado a la derecha
struct Step {
    float wait;
    char op;
    const char* text;
    int tone;
};

// Los numeros de `crt_monitor.gd`.
constexpr float kPowerOnDelay = 0.3f;
constexpr float kPowerOnTime = 0.3f;
constexpr float kPressHold = 0.14f;
constexpr float kPowerOffTime = 0.5f;
constexpr float kLookDelay = 0.35f;

// Los de `look_illusion.gd`. El angulo final alli se calcula de la malla; aqui
// es fijo y holgado: con la camara a 3 unidades y 54 grados de FOV el monitor
// entero queda bajo el borde desde ~50.
constexpr float kLookUp = 58.0f;
constexpr float kAnticipation = 2.5f;
constexpr float kAnticipationTime = 0.25f;
constexpr float kLookTime = 1.9f;
constexpr float kOvershoot = 0.035f;
constexpr float kSettleTime = 0.55f;
constexpr float kRoll = 2.0f;
constexpr float kNeckY = -0.35f;
constexpr float kNeckZ = -0.25f; // +Z es al frente: el cuello queda detras
constexpr float kRadians = 3.14159265f / 180.0f;

float Saturate(float t) { return std::clamp(t, 0.0f, 1.0f); }
float SineInOut(float t) { return 0.5f - 0.5f * std::cos(Saturate(t) * 3.14159265f); }
float SineOut(float t) { return std::sin(Saturate(t) * 1.5707963f); }
float CubicInOut(float t) {
    t = Saturate(t);
    return t < 0.5f ? 4.0f * t * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, 3.0f) / 2.0f;
}

constexpr int kTabY = 21;
constexpr int kRowsY = 40;
constexpr int kRowH = 12;
constexpr int kLabelX = 16;
constexpr int kBarX = 122;
constexpr int kSegW = 4;
constexpr int kSegGap = 1;

std::string Repeat(char c, int n) { return n > 0 ? std::string(static_cast<size_t>(n), c) : std::string(); }

} // namespace

class CrtTerminal : public IScript, public Interactable {
public:
    void OnStart() override {
        m_monitor = FindByPath(SceneService::MutableRoots(), "StaticBody3D");
        m_wanted = GameFlow::Wanted();
        m_started = false;
        m_state = State::Off;

        MeasureScreen();
        m_screen = Screens::Create("Crt", m_screenW, m_screenH);
        if (m_screen == kNoScreen) return;
        Screens::SetClearColor(m_screen, kBackground);
        Screens::Show(m_screen, gameObject, 0);
        GameWorld::Register(gameObject, this);

        m_glow = nullptr;
        if (m_monitor) {
            m_rest = m_monitor->transform;
            GameObject* glow = FindByPath(SceneService::MutableRoots(), "StaticBody3D/ScreenGlow");
            if (glow && glow->light) {
                m_glow = glow;
                m_glowIntensity = glow->light->intensity;
                glow->light->color = {kPhosphor.r, kPhosphor.g, kPhosphor.b};
            }
        }
        // La luz de relleno gris (`AreaLight3D` del original). Fija en la escena y
        // no hija del monitor: con la pantalla apagada deja ver los bordes, y al
        // levantar la mirada el monitor sale de ella y se pierde en lo oscuro.
        m_fill = FindByPath(SceneService::MutableRoots(), "AreaLight3D");
        // Instancia propia: el apagado no puede tocar a los otros monitores,
        // que comparten `Screen.strmat`.
        m_material = SceneService::UniqueMaterial(*gameObject);
        SetCollapse(1.0f);
    }

    void OnDestroy() override {
        GameWorld::Unregister(gameObject);
        Screens::Hide(gameObject);
        if (m_monitor) {
            m_monitor->transform = m_rest;
            m_monitor->active = true;
        }
        if (m_glow) m_glow->light->intensity = m_glowIntensity;
        if (m_fill) m_fill->active = false;
    }

    void OnUpdate(float deltaTime) override {
        if (m_screen == kNoScreen) return;
        if (!m_started) {
            // En el primer frame y no en OnStart, por lo mismo que el menu: los
            // demas scripts ya arrancaron.
            m_started = true;
            if (!m_wanted) {
                if (m_monitor) m_monitor->active = false;
                return;
            }
            if (!m_monitor) {
                GameFlow::SetViewCleared(); // sin monitor, el menu no puede quedar esperando
                return;
            }
            if (GameFlow::TakeSkipBoot()) {
                Pose(kLookUp, 0.0f);
                m_monitor->active = false;
                m_state = State::Gone;
                GameFlow::SetViewCleared();
            } else {
                StartCoroutine(PowerOn(Phase::Boot), gameObject);
            }
        }
        if (!m_wanted) return;

        m_time += deltaTime;
        m_pageTime += deltaTime;
        m_savedFlash = std::max(m_savedFlash - deltaTime, 0.0f);

        const GameFlow::CrtRequest request = GameFlow::TakeCrtRequest();
        if (request != GameFlow::CrtRequest::None && m_state == State::Gone) {
            StartCoroutine(ComeBack(request == GameFlow::CrtRequest::Settings ? Phase::Settings : Phase::Endings),
                           gameObject);
        }

        UpdatePlane();
        // Solo mientras el monitor esta a la vista: en la sala sobraria.
        if (m_fill) m_fill->active = m_state != State::Gone;
        Wheel();
        Draw(Screens::Frame(m_screen));
    }

    // --- El puntero -------------------------------------------------------

    void OnPointerExit() override { m_hover.clear(); }

    void OnPointerOver(const RaycastHit& hit) override {
        const std::string id = m_state == State::Interactive ? HitTest(hit) : std::string();
        if (!id.empty() && id != m_hover) Sfx::Play("crt_hover");
        m_hover = id;
    }

    void OnClicked(const RaycastHit& hit) override {
        if (m_state != State::Interactive) return;
        const std::string id = HitTest(hit);
        if (id.empty()) return;

        if (id == "initialize" || id == "back") {
            if (id == "initialize") Log::Info(L"[r2] crt: INITIALIZE SYSTEMS");
            m_pressed = id;
            Sfx::Play("crt_click");
            StartCoroutine(ShutDown(), gameObject);
            return;
        }
        if (id.rfind("tab_", 0) == 0) {
            const int tab = id[4] - '0';
            if (tab == m_tab) return;
            m_tab = tab;
            m_hits.clear();
            Sfx::Play("crt_click", -2.0f);
            return;
        }
        if (id == "reset") {
            // Pide confirmacion: el primer clic solo arma.
            if (m_resetArmed) {
                GameWorld::ResetEndings();
                m_savedFlash = 0.9f;
            }
            m_resetArmed = !m_resetArmed;
            Sfx::Play("crt_click", -2.0f);
            return;
        }
        const Row* row = FindRow(id);
        if (!row) return;
        const int value = Settings::Get(id);
        if (row->kind == 't') {
            Settings::Toggle(id);
        } else if (row->kind == 'g') {
            Settings::Set(id, (value + 2) % 3); // HIGH -> MED -> FAST -> HIGH
        } else {
            int px = 0, py = 0;
            if (!TexelAt(hit, px, py)) return;
            const int barW = 10 * (kSegW + kSegGap) - kSegGap;
            if (px < kBarX - 2 || px >= kBarX + barW + 2) return;
            int level = std::clamp((px - kBarX) / (kSegW + kSegGap), 0, 9) + 1;
            if (level == 1 && value == 1) level = 0; // el primero, ya en 1, silencia
            Settings::Set(id, level);
        }
        m_savedFlash = 0.9f;
        Sfx::Play("crt_click", -2.0f);
    }

private:
    enum class Phase { Blank, Boot, Menu, Settings, Endings };
    enum class State { Off, Booting, Interactive, ShuttingDown, Gone, Returning };

    // --- Encender, apagar y mirar -----------------------------------------

    void SetCollapse(float collapse) {
        if (m_material) {
            const bool gentle = Settings::ReduceFlashing();
            m_material->userParams[0] = {collapse, 1.0f, 0.0f, 0.0f};
            // Con REDUCE FLASHING la linea del apagado no es casi blanca.
            m_material->userParams[1] = gentle ? DirectX::XMFLOAT4{0.7f, 0.46f, 0.08f, 1.0f}
                                               : DirectX::XMFLOAT4{1.0f, 0.92f, 0.75f, 1.0f};
        }
        if (m_glow) m_glow->light->intensity = m_glowIntensity * (1.0f - collapse);
    }

    // El plano de referencia sigue al monitor mientras sube y baja.
    void UpdatePlane() {
        if (!m_material || !m_monitor) return;
        const Transform& t = m_monitor->transform;
        const float pitch = (t.rotation[0] - m_rest.rotation[0]) * kRadians;
        const float s = std::sin(pitch), k = std::cos(pitch);
        m_material->userParams[2] = {t.position[0], t.position[1] - kPlaneZ * s, t.position[2] + kPlaneZ * k, 1.0f};
        m_material->userParams[3] = {1.0f, 0.0f, 0.0f, m_halfW};
        m_material->userParams[4] = {0.0f, k, s, m_halfH};
    }

    // Del punto acertado al pixel de la maqueta, con la proyeccion del shader.
    // Solo se clica con el monitor en reposo, asi que el plano es z constante.
    bool TexelAt(const RaycastHit& hit, int& px, int& py) const {
        const GameObject* camera = FindByPath(SceneService::MutableRoots(), "Camera3D");
        if (!camera) return false;
        const float* eye = camera->transform.position;
        const float denom = hit.point.z - eye[2];
        if (std::fabs(denom) < 1e-4f) return false;
        const float t = (m_rest.position[2] + kPlaneZ - eye[2]) / denom;
        const float x = eye[0] + (hit.point.x - eye[0]) * t - m_rest.position[0];
        const float y = eye[1] + (hit.point.y - eye[1]) * t - m_rest.position[1];
        const float u = x / (2.0f * m_halfW) + 0.5f;
        const float v = 0.5f - y / (2.0f * m_halfH);
        px = static_cast<int>(std::floor(u * m_screenW)) - m_offsetX;
        py = static_cast<int>(std::floor(v * m_screenH)) - m_offsetY;
        return true;
    }

    // Cuantos pixeles de la escena (180 filas) ocupa el vidrio desde donde este
    // la camara. Nunca menos que la maqueta.
    //
    // El vidrio casi nunca mide un numero entero de pixeles (208,65 con la
    // camara a 2,2 m), y estirar la textura sobre el se comia o duplicaba
    // columnas. Por eso el plano que usa el shader no mide lo que la malla sino
    // lo que la TEXTURA: ancho y alto pares (bordes en pixel entero de una
    // imagen de 320x180) y medio tamano = texeles / pixeles por metro.
    void MeasureScreen() {
        const GameObject* camera = FindByPath(SceneService::MutableRoots(), "Camera3D");
        float perMeter = 0.0f;
        if (camera && camera->camera && m_monitor) {
            const float distance = m_monitor->transform.position[2] + kPlaneZ - camera->transform.position[2];
            const float visible = 2.0f * distance * std::tan(camera->camera->fovYDegrees * 0.5f * kRadians);
            if (visible > 0.0f) perMeter = 180.0f / visible;
        }
        if (perMeter > 0.0f) {
            m_screenW = 2 * static_cast<int>(std::lround(kHalfW * perMeter));
            m_screenH = 2 * static_cast<int>(std::lround(kHalfH * perMeter));
        }
        m_screenW = std::max(m_screenW, kWidth);
        m_screenH = std::max(m_screenH, kHeight);
        m_halfW = perMeter > 0.0f ? m_screenW / (2.0f * perMeter) : kHalfW;
        m_halfH = perMeter > 0.0f ? m_screenH / (2.0f * perMeter) : kHalfH;
        m_offsetX = (m_screenW - kWidth) / 2;
        m_offsetY = (m_screenH - kHeight) / 2;
    }

    Co PowerOn(Phase page) {
        m_state = State::Booting;
        co_await WaitSeconds(kPowerOnDelay);
        Sfx::Play("crt_power_on");
        StartCoroutine(RunPage(page), gameObject);
        for (float t = 0.0f; t < kPowerOnTime; t += GameTime::Delta()) {
            const float left = 1.0f - t / kPowerOnTime;
            SetCollapse(left * left);
            co_await NextFrame();
        }
        SetCollapse(0.0f);
    }

    Co ShutDown() {
        m_state = State::ShuttingDown;
        co_await WaitSeconds(kPressHold);
        m_pressed.clear();
        m_hover.clear();
        Sfx::Play("crt_power_off");
        for (float t = 0.0f; t < kPowerOffTime; t += GameTime::Delta()) {
            SetCollapse(1.0f - std::cos(t / kPowerOffTime * 1.5707963f));
            co_await NextFrame();
        }
        SetCollapse(1.0f);
        m_phase = Phase::Blank;
        co_await WaitSeconds(kLookDelay);

        for (float t = 0.0f; t < kAnticipationTime + kLookTime + kSettleTime; t += GameTime::Delta()) {
            Look(t, false);
            co_await NextFrame();
        }
        m_monitor->active = false;
        m_state = State::Gone;
        GameFlow::SetViewCleared();
    }

    Co ComeBack(Phase page) {
        m_state = State::Returning;
        m_resetArmed = false;
        Pose(kLookUp, 0.0f);
        m_monitor->active = true;
        for (float t = 0.0f; t < kAnticipationTime + kLookTime + kSettleTime; t += GameTime::Delta()) {
            Look(t, true);
            co_await NextFrame();
        }
        m_monitor->transform = m_rest;
        StartCoroutine(PowerOn(page), gameObject);
    }

    // El gesto: un bajon de anticipacion, el recorrido, pasarse un poco y
    // asentarse. `back` lo recorre hacia abajo.
    void Look(float t, bool back) {
        const float from = back ? kLookUp : 0.0f;
        const float to = back ? 0.0f : kLookUp;
        const float dir = back ? -1.0f : 1.0f;
        const float dip = from - dir * kAnticipation;
        const float peak = to + dir * kLookUp * kOvershoot;
        float pitch;
        if (t < kAnticipationTime) {
            pitch = from + (dip - from) * SineOut(t / kAnticipationTime);
        } else if (t < kAnticipationTime + kLookTime) {
            pitch = dip + (peak - dip) * CubicInOut((t - kAnticipationTime) / kLookTime);
        } else {
            pitch = peak + (to - peak) * SineInOut((t - kAnticipationTime - kLookTime) / kSettleTime);
        }
        const float side = Saturate((t - kAnticipationTime) / (kLookTime + kSettleTime * 0.5f));
        Pose(pitch, std::sin(side * 3.14159265f) * kRoll * dir);
    }

    // El monitor visto desde una cabeza girada `pitch` grados sobre el cuello.
    void Pose(float pitch, float roll) {
        const GameObject* camera = FindByPath(SceneService::MutableRoots(), "Camera3D");
        const float cz = camera ? camera->transform.position[2] : -1.528f;
        const float cy = camera ? camera->transform.position[1] : 0.0f;
        const float y = m_rest.position[1] - cy - kNeckY;
        const float z = m_rest.position[2] - cz - kNeckZ;
        const float s = std::sin(pitch * kRadians), k = std::cos(pitch * kRadians);
        m_monitor->transform = m_rest;
        m_monitor->transform.position[1] = cy + kNeckY + y * k - z * s;
        m_monitor->transform.position[2] = cz + kNeckZ + y * s + z * k;
        m_monitor->transform.rotation[0] = m_rest.rotation[0] + pitch;
        m_monitor->transform.rotation[2] = m_rest.rotation[2] + roll;
    }

    // --- Las paginas ------------------------------------------------------

    Co RunPage(Phase page) {
        if (page == Phase::Boot) {
            co_await Boot();
            OpenPage(Phase::Menu);
            co_return;
        }

        m_phase = Phase::Boot;
        m_lines.clear();
        m_hits.clear();
        const bool settings = page == Phase::Settings;
        char count[16];
        if (settings) {
            std::snprintf(count, sizeof(count), "11 KEYS");
        } else {
            std::snprintf(count, sizeof(count), "%d/%d", GameWorld::EndingsLedger().Count(), Endings::kCount);
        }
        const Step steps[] = {
            {0.00f, 'L', settings ? "> MOUNT /USR/CFG" : "> MOUNT /VAR/LOG", 1},
            {0.06f, 'S', "OK", 2},
            {0.05f, 'L', settings ? "> READ USER.CFG" : "> READ ENDINGS.LOG", 1},
            {0.08f, 'S', count, 2},
            {0.05f, 'L', settings ? "> OPEN SETTINGS" : "> DECRYPT RECORDS", 1},
            {0.16f, 'L', "", 1},
        };
        for (const Step& step : steps) co_await Run(step);
        m_phase = Phase::Blank;
        co_await WaitSeconds(0.12f);
        OpenPage(page);
    }

    // --- El arranque ------------------------------------------------------

    Co Boot() {
        m_phase = Phase::Boot;
        m_lines.clear();
        m_hits.clear();

        static const Step kHead[] = {
            {0.00f, 'L', "AN0MALY BIOS V2.07", 2},
            {0.04f, 'L', "NULLPOINT SYSTEMS", 0},
            {0.06f, 'L', "", 1},
            {0.05f, 'L', "CPU 68030 25MHZ", 1},
            {0.07f, 'S', "OK", 2},
        };
        for (const Step& step : kHead) co_await Run(step);

        // El contador de memoria: la cifra corre en pocas actualizaciones. Es
        // una linea que se REEMPLAZA, no cinco lineas.
        static const int kMemory[] = {512, 1024, 2048, 3072, 4096};
        for (int i = 0; i < 5; ++i) {
            char buffer[32];
            std::snprintf(buffer, sizeof(buffer), "MEM %05dK", kMemory[i]);
            co_await Run(Step{0.025f, i == 0 ? 'L' : 'R', buffer, 1});
        }
        co_await Run(Step{0.03f, 'S', "OK", 2});

        static const Step kMount[] = {
            {0.08f, 'L', "> MOUNT /DEV/CORE0", 1},
            {0.07f, 'S', "OK", 2},
            {0.06f, 'L', "> LOAD SINGULARITY.SYS", 1},
        };
        for (const Step& step : kMount) co_await Run(step);

        // La barra de carga, tambien reemplazando la misma linea.
        for (int i = 0; i <= 10; i += 2) {
            const std::string bar =
                "  [" + Repeat('#', i) + Repeat('.', 10 - i) + "] " + Pct(i * 10);
            co_await Run(Step{0.035f, i == 0 ? 'L' : 'R', bar.c_str(), i < 10 ? 0 : 2});
        }

        static const Step kTail[] = {
            {0.07f, 'L', "> CALIB LASER ARRAY", 1},
            {0.05f, 'L', "  L1", 1},
            {0.05f, 'A', " OK L2", 1},
            {0.05f, 'A', " OK L3", 1},
            {0.05f, 'A', " OK L4", 1},
            {0.05f, 'A', " OK", 2},
            {0.05f, 'L', "> SYNC PHASE LOCK", 1},
            {0.05f, 'S', "OK", 2},
            {0.04f, 'L', "> CONTAINMENT", 1},
            {0.06f, 'S', "ARMED", 2},
            {0.04f, 'L', "> GRAVITY WELL", 1},
            {0.06f, 'S', "STANDBY", 1},
            {0.10f, 'L', "", 1},
            {0.06f, 'L', "SYSTEM READY.", 2},
            {0.22f, 'L', "", 1},
        };
        for (const Step& step : kTail) co_await Run(step);

        // La pantalla se queda en negro un momento antes del menu. Es lo que
        // hace que el menu se lea como otra cosa y no como la continuacion del
        // arranque.
        m_phase = Phase::Blank;
        co_await WaitSeconds(0.12f);
    }

    Co Run(const Step& step) {
        if (step.wait > 0.0f) co_await WaitSeconds(step.wait);
        Apply(step.op, step.text, step.tone);
        if (step.op == 'S') {
            Sfx::Play("crt_ok");
        } else if (step.text[0] != '\0') {
            Sfx::Play("crt_type", -1.0f, Sfx::Rand(0.94f, 1.08f));
        }
    }

    static std::string Pct(int value) {
        char buffer[16];
        std::snprintf(buffer, sizeof(buffer), "%3d%%", value);
        return buffer;
    }

    void Apply(char op, const std::string& text, int tone) {
        switch (op) {
            case 'L':
                m_lines.push_back({{text, tone}});
                break;
            case 'A':
                if (!m_lines.empty()) m_lines.back().push_back({text, tone});
                break;
            case 'R':
                if (!m_lines.empty()) m_lines.back() = {{text, tone}};
                break;
            case 'S': {
                // El estado alineado a la derecha, con puntos hasta el. Se
                // cuenta lo YA escrito en la linea, asi que la cantidad de
                // puntos sale sola y no hay que contarla a mano por paso.
                if (m_lines.empty()) break;
                int used = 0;
                for (const Segment& seg : m_lines.back()) used += static_cast<int>(seg.text.size());
                const int dots = kCols - used - static_cast<int>(text.size()) - 2;
                m_lines.back().push_back({" " + Repeat('.', dots) + " ", 0});
                m_lines.back().push_back({text, tone});
                break;
            }
            default:
                break;
        }
    }

    void OpenPage(Phase page) {
        m_pageTime = 0.0f;
        m_hover.clear();
        m_pressed.clear();
        m_hits.clear();
        m_resetArmed = false;
        m_phase = page;
        m_state = State::Interactive;
    }

    void Draw(UiDrawList& ui) {
        switch (m_phase) {
            case Phase::Blank:
                return;
            case Phase::Boot:
                DrawBoot(ui);
                return;
            case Phase::Menu:
                DrawMenu(ui);
                break;
            case Phase::Settings:
                DrawSettings(ui);
                break;
            case Phase::Endings:
                DrawEndings(ui);
                break;
        }
        DrawRevealCover(ui);
    }

    // --- Dibujo -----------------------------------------------------------

    void Text(UiDrawList& ui, const std::string& text, int x, int y, const UiColor& color,
              int scale = 1) const {
        ui.AddText(static_cast<float>(x + m_offsetX), static_cast<float>(y + m_offsetY), text, color, scale);
    }

    void Rect(UiDrawList& ui, int x, int y, int w, int h, const UiColor& color) const {
        if (w <= 0 || h <= 0) return;
        ui.AddRect(UiRect{static_cast<float>(x + m_offsetX), static_cast<float>(y + m_offsetY), static_cast<float>(w),
                          static_cast<float>(h)},
                   color);
    }

    void DrawBoot(UiDrawList& ui) {
        // Solo caben tantas lineas: las viejas se van por arriba, como en una
        // consola de verdad.
        const int rows = (kHeight - kMarginY * 2) / kLineH;
        const int first = std::max(0, static_cast<int>(m_lines.size()) - rows);
        int y = kMarginY;
        int endX = kMarginX;
        for (size_t li = static_cast<size_t>(first); li < m_lines.size(); ++li) {
            int x = kMarginX;
            for (const Segment& seg : m_lines[li]) {
                Text(ui, seg.text, x, y, Tone(seg.tone));
                x += static_cast<int>(seg.text.size()) * kGlyphAdvance;
            }
            endX = x;
            y += kLineH;
        }
        // El cursor de bloque parpadeando detras del ultimo caracter.
        if (!m_lines.empty() && std::fmod(m_time, 0.24f) < 0.12f) {
            Rect(ui, endX, y - kLineH, 5, 7, kPhosphor);
        }
    }

    // El barrido de aparicion de una pagina (0..1).
    float Reveal() const { return std::min(m_pageTime / 0.3f, 1.0f); }

    // Tapa lo que el barrido todavia no revelo, con una linea brillante en el
    // frente. Se dibuja ENCIMA de la pagina en vez de recortarla: la pagina no
    // tiene que saber que existe un barrido, y asi el mismo efecto sirve para
    // cualquier pagina que venga despues.
    void DrawRevealCover(UiDrawList& ui) {
        const float reveal = Reveal();
        if (reveal >= 1.0f) return;
        const int y = static_cast<int>(reveal * kHeight);
        Rect(ui, 0, y, kWidth, kHeight - y, kBackground);
        Rect(ui, 0, y, kWidth, 1, TowardWhite(kPhosphor, 0.5f));
    }

    // Boton de texto con marco de 1 px; relleno al pasar el puntero o al
    // pulsarlo. Registra su zona clicable al dibujarse, que es lo que hace
    // imposible que la zona y el dibujo se desincronicen.
    void DrawFrameButton(UiDrawList& ui, const std::string& id, const std::string& text, int centerX,
                         int y) {
        const int bw = MeasureTextWidth(text) + 16;
        const int x = centerX - bw / 2;
        constexpr int kH = 17;

        // Dos pixeles mas de zona que de marco: el boton es de 17 px de alto en
        // una pantalla que el jugador mira desde un metro y a traves de un
        // cristal curvo, asi que fallar por un pixel tiene que perdonarse.
        m_hits[id] = Hit{x - 2, y - 2, bw + 4, kH + 4};

        const bool filled = m_hover == id || m_pressed == id;
        if (m_pressed == id) {
            Rect(ui, x, y, bw, kH, TowardWhite(kPhosphor, 0.6f));
        } else if (m_hover == id) {
            Rect(ui, x, y, bw, kH, kPhosphor);
        } else {
            Rect(ui, x + 1, y, bw - 2, 1, kPhosphor);
            Rect(ui, x + 1, y + kH - 1, bw - 2, 1, kPhosphor);
            Rect(ui, x, y + 1, 1, kH - 2, kPhosphor);
            Rect(ui, x + bw - 1, y + 1, 1, kH - 2, kPhosphor);
        }
        Text(ui, text, x + 8, y + 5, filled ? kBackground : kPhosphor);
        m_buttonX = x;
        m_buttonW = bw;
        m_buttonY = y;
    }

    void DrawMenu(UiDrawList& ui) {
        const int cx = kWidth / 2;

        // El titulo va a escala 2 y con un pixel de separacion extra entre
        // letras, asi que se dibuja glifo a glifo: `AddText` no tiene tracking,
        // y a doble escala la diferencia entre 12 y 14 pixeles por letra es
        // justo lo que separa un titulo de una palabra.
        constexpr int kTitleScale = 2;
        constexpr int kTitleAdvance = (kGlyphAdvance + 1) * kTitleScale;
        const std::string title = kTitle;
        const int tw = static_cast<int>(title.size()) * kTitleAdvance - kTitleScale;
        int tx = cx - tw / 2;
        for (char c : title) {
            Text(ui, std::string(1, c), tx, 24, kPhosphor, kTitleScale);
            tx += kTitleAdvance;
        }

        const std::string sub = "CORE CONTROL UNIT";
        Text(ui, sub, cx - MeasureTextWidth(sub) / 2, 46, Tone(0));

        // Un filete con un hueco en el medio, a modo de separador.
        constexpr int kLineY = 58;
        Rect(ui, cx - 44, kLineY, 40, 1, Tone(0));
        Rect(ui, cx + 4, kLineY, 40, 1, Tone(0));
        Rect(ui, cx - 1, kLineY - 1, 2, 3, kPhosphor);

        DrawFrameButton(ui, "initialize", kInitializeText, cx, 72);

        // Las flechas que "respiran" hacia el boton. Solo cuando el puntero no
        // esta encima: una vez que el jugador lo encontro, invitarlo a
        // encontrarlo es ruido.
        if (m_hover != "initialize" && m_pressed != "initialize") {
            const int nudge = std::fmod(m_pageTime, 0.8f) < 0.4f ? 1 : 0;
            Text(ui, ">", m_buttonX - 9 + nudge, m_buttonY + 5, Tone(0));
            Text(ui, "<", m_buttonX + m_buttonW + 4 - nudge, m_buttonY + 5, Tone(0));
        }

        const std::string status = "STATUS: STANDBY";
        const int stw = MeasureTextWidth(status);
        const int sx = cx - (stw + 6) / 2;
        Text(ui, status, sx, 110, Tone(0));
        if (std::fmod(m_pageTime, 1.0f) < 0.5f) Rect(ui, sx + stw + 2, 110, 5, 7, Tone(0));
    }

    void Right(UiDrawList& ui, const std::string& text, int right, int y, const UiColor& color) const {
        Text(ui, text, right - MeasureTextWidth(text), y, color);
    }

    void DottedLine(UiDrawList& ui, int y) const {
        for (int x = kMarginX; x < kWidth - kMarginX; x += 2) Rect(ui, x, y, 1, 1, Tone(0));
    }

    const Row* FindRow(const std::string& id) const {
        const Tab& tab = kTabs[m_tab];
        for (int i = 0; i < tab.count; ++i) {
            if (id == tab.rows[i].id) return &tab.rows[i];
        }
        return nullptr;
    }

    // La rueda sobre una barra de volumen: +-1.
    void Wheel() {
        const float delta = InputService::Actions().WheelDelta();
        if (delta == 0.0f || m_state != State::Interactive || m_phase != Phase::Settings) return;
        const Row* row = FindRow(m_hover);
        if (!row || row->kind != 'l') return;
        const int before = Settings::Get(row->id);
        Settings::Set(row->id, std::clamp(before + (delta > 0.0f ? 1 : -1), 0, Settings::kLevelMax));
        if (Settings::Get(row->id) == before) return;
        m_savedFlash = 0.9f;
        Sfx::Play("crt_hover", 2.0f, delta > 0.0f ? 1.15f : 0.9f);
    }

    // "ON  OFF" y "HIGH MED FAST": la opcion activa va rellena.
    void Options(UiDrawList& ui, const char* const* opts, int count, int active, int y) const {
        int x = kWidth - kMarginX;
        for (int i = count - 1; i >= 0; --i) {
            const int tw = MeasureTextWidth(opts[i]);
            x -= tw + (i == count - 1 ? 1 : 8);
            if (i == active) {
                Rect(ui, x - 2, y - 1, tw + 4, 9, kPhosphor);
                Text(ui, opts[i], x, y, kBackground);
            } else {
                Text(ui, opts[i], x, y, Tone(0));
            }
        }
    }

    void DrawSettings(UiDrawList& ui) {
        const int right = kWidth - kMarginX;
        m_hits.clear();
        Text(ui, "SYSTEM SETTINGS", kMarginX, kMarginY, Tone(2));
        Right(ui, m_savedFlash > 0.0f ? "SAVED" : "USER.CFG", right, kMarginY,
              m_savedFlash > 0.0f ? kPhosphor : Tone(0));

        int total = 0;
        for (const Tab& tab : kTabs) total += MeasureTextWidth(tab.name) + 8;
        const int gap = (right - kMarginX - total) / (kTabCount - 1);
        int x = kMarginX;
        for (int i = 0; i < kTabCount; ++i) {
            const std::string id = "tab_" + std::to_string(i);
            const int w = MeasureTextWidth(kTabs[i].name) + 8;
            m_hits[id] = Hit{x - 1, kTabY - 1, w + 2, 13};
            UiColor color = Tone(0);
            if (i == m_tab) {
                Rect(ui, x, kTabY, w, 11, kPhosphor);
                color = kBackground;
            } else if (m_hover == id) {
                Rect(ui, x, kTabY, w, 11, Darken(kPhosphor, 0.78f));
                color = kPhosphor;
            }
            Text(ui, kTabs[i].name, x + 4, kTabY + 2, color);
            x += w + gap;
        }
        Rect(ui, kMarginX, kTabY + 11, right - kMarginX, 1, kPhosphor);

        static const char* const kOnOff[] = {"ON", "OFF"};
        static const char* const kQuality[] = {"HIGH", "MED", "FAST"};
        const Tab& tab = kTabs[m_tab];
        for (int i = 0; i < tab.count; ++i) {
            const Row& row = tab.rows[i];
            const int y = kRowsY + i * kRowH;
            const bool hot = m_hover == row.id;
            const Hit band{kMarginX - 3, y - 3, right - kMarginX + 6, kRowH - 1};
            m_hits[row.id] = band;
            if (hot) {
                Rect(ui, band.x, band.y, band.w, band.h, Darken(kPhosphor, 0.82f));
                Text(ui, ">", kMarginX - 1, y, kPhosphor);
            }
            Text(ui, row.label, kLabelX, y, hot ? kPhosphor : Darken(kPhosphor, 0.12f));

            const int value = Settings::Get(row.id);
            if (row.kind == 't') {
                Options(ui, kOnOff, 2, value ? 0 : 1, y);
            } else if (row.kind == 'g') {
                Options(ui, kQuality, 3, 2 - std::clamp(value, 0, 2), y);
            } else {
                for (int seg = 0; seg < 10; ++seg) {
                    Rect(ui, kBarX + seg * (kSegW + kSegGap), y, kSegW, 7,
                         seg < value ? kPhosphor : Darken(kPhosphor, 0.78f));
                }
                Right(ui, std::to_string(value * 10) + "%", kBarX - 3, y,
                      value > 0 ? Tone(0) : Darken(Tone(0), 0.4f));
            }
        }

        if (const Row* hot = FindRow(m_hover)) {
            Text(ui, hot->desc, kWidth / 2 - MeasureTextWidth(hot->desc) / 2, 94, Tone(0));
        }
        DottedLine(ui, 107);
        DrawFrameButton(ui, "back", "< BACK", kWidth / 2, 113);
    }

    void DrawEndings(UiDrawList& ui) {
        const Endings& ledger = GameWorld::EndingsLedger();
        const auto& all = Endings::All();
        const int right = kWidth - kMarginX;
        m_hits.clear();
        Text(ui, "ENDINGS LOG", kMarginX, kMarginY, Tone(2));
        Right(ui,
              m_savedFlash > 0.0f ? std::string("WIPED")
                                  : std::to_string(ledger.Count()) + "/" + std::to_string(Endings::kCount),
              right, kMarginY, m_savedFlash > 0.0f ? kPhosphor : Tone(0));
        DottedLine(ui, 19);

        constexpr int kTop = 22;
        constexpr int kClueY = 95;
        const int step = std::clamp((kClueY - 3 - kTop) / Endings::kCount, 9, 13);
        std::vector<const EndingInfo*> locked;
        for (int i = 0; i < Endings::kCount; ++i) {
            const EndingInfo& e = all[static_cast<size_t>(i)];
            const int y = kTop + i * step;
            const bool got = ledger.IsUnlocked(e.id);
            char number[8];
            std::snprintf(number, sizeof(number), "%02d", i + 1);
            Text(ui, number, kMarginX, y, got ? Tone(2) : Tone(0));
            if (got) {
                Text(ui, e.title, kMarginX + 16, y, kPhosphor);
                Right(ui, "REC", right - 6, y, Tone(0));
                if (std::fmod(m_time + i * 0.3f, 1.6f) < 1.2f) Rect(ui, right - 3, y + 2, 3, 3, Tone(2));
            } else {
                locked.push_back(&e);
                // Titulo oculto: bloques que titilan y dejan ver el largo.
                std::string hidden = e.title;
                for (size_t k = 0; k < hidden.size(); ++k) {
                    if (hidden[k] != ' ') hidden[k] = std::fmod(m_time * 3.0f + k * 0.37f, 2.0f) < 1.0f ? '#' : '-';
                }
                Text(ui, hidden, kMarginX + 16, y, Darken(Tone(0), 0.3f));
            }
        }

        // La pista de un final que falte, rotando.
        if (locked.empty()) {
            Text(ui, "ALL OUTCOMES RECORDED", kMarginX, kClueY, Tone(2));
        } else {
            const size_t pick = static_cast<size_t>(m_time / 3.5f) % locked.size();
            Text(ui, std::string("> ") + locked[pick]->hint, kMarginX, kClueY, Darken(Tone(0), 0.2f));
        }

        DottedLine(ui, 102);
        DrawFrameButton(ui, "back", "< BACK", kWidth / 2 - 36, 110);
        if (m_resetArmed && m_hover != "reset") m_resetArmed = false; // si el puntero se va, se desarma
        DrawFrameButton(ui, "reset", m_resetArmed ? "CONFIRM?" : "RESET", kWidth / 2 + 40, 110);
    }

    // --- De un rayo a un boton --------------------------------------------

    // Solo cuenta lo YA revelado: no se puede clicar algo que todavia no se ve.
    // Es la regla del original y no es cosmetica - el barrido dura 0,3 s, o sea
    // lo suficiente para que un clic apurado apretara un boton invisible.
    std::string HitTest(const RaycastHit& hit) const {
        if (m_phase == Phase::Blank || m_phase == Phase::Boot) return {};
        if (Reveal() < 1.0f) return {};

        int px = 0, py = 0;
        if (!TexelAt(hit, px, py)) return {};

        for (const auto& entry : m_hits) {
            const Hit& r = entry.second;
            if (px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h) return entry.first;
        }
        return {};
    }

    struct Segment {
        std::string text;
        int tone = 1;
    };
    struct Hit {
        int x = 0, y = 0, w = 0, h = 0;
    };

    ScreenId m_screen = kNoScreen;
    Phase m_phase = Phase::Blank;
    float m_time = 0.0f;
    float m_pageTime = 0.0f;

    std::vector<std::vector<Segment>> m_lines;
    std::unordered_map<std::string, Hit> m_hits;
    std::string m_hover;
    std::string m_pressed;

    // Donde quedo el boton, para colgarle las flechas sin recalcular su ancho.
    int m_buttonX = 0, m_buttonY = 0, m_buttonW = 0;

    State m_state = State::Off;
    bool m_wanted = false;
    bool m_started = false;
    int m_tab = 0;
    float m_savedFlash = 0.0f;
    bool m_resetArmed = false;

    GameObject* m_monitor = nullptr;
    Transform m_rest;
    GameObject* m_glow = nullptr;
    float m_glowIntensity = 0.0f;
    Material* m_material = nullptr;
    int m_screenW = 214, m_screenH = 160, m_offsetX = 17, m_offsetY = 12;
    float m_halfW = kHalfW, m_halfH = kHalfH; // el plano del shader (ver MeasureScreen)
    GameObject* m_fill = nullptr;
};

STRACE_REGISTER_SCRIPT(CrtTerminal)

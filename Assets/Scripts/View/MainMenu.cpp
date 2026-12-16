// El menu principal flotando en la oscuridad y la entrada al juego. R7, primer
// paquete. Port de `main_menu.gd` + `menu_button.gd` + `game_intro.gd`.
//
//   la sala oculta y a oscuras -> el titulo y tres botones se materializan ->
//   ENTER THE ANOMALY -> el menu se disuelve -> negro -> golpe de luces y
//   destello -> los tubos pelean por prender -> sala a la vista y la musica
//
// QUE SE PORTA IGUAL Y QUE CAMBIA
//
// Igual: los tiempos (1 s de espera, titulo en 1,4 s, botones en cascada desde
// 0,8 s, 0,8 s de negro, el golpe, los dos tirones de los tubos), los colores
// y el comportamiento de los botones (marcadores que se acercan, linea que se
// abre desde el centro, destello naranja al pulsar), y que con REDUCE FLASHING
// no hay destello ni parpadeo.
//
// Cambia, y lo dice aqui para que no parezca un descuido:
//
//   - EL TITULO SON RECTANGULOS (`Data/TitleBitmap.h`, generado del PNG): un
//     script no puede cargar una imagen. La disolucion Bayer de
//     `dither_reveal.gdshader` se hace pixel a pixel al dibujarlo.
//   - LOS BOTONES APARECEN CON UN FUNDIDO DE ALFA; el post-proceso del juego ya
//     los trama.
//   - El menu no sale solo: primero el CRT (`View/CrtTerminal`), y vuelve cada
//     vez que el monitor sale de cuadro. SETTINGS y ENDINGS son paginas suyas.
//
// EL MUNDO SE ESCONDE APAGANDO SUS RAICES, y se hace en el PRIMER OnUpdate y no
// en el OnStart: el gestor de scripts reune las instancias de lo que esta
// activo ANTES de los OnStart, asi que a esas alturas ya estan todas creadas
// y apagar el arbol solo afecta a lo que se dibuja y se clica - que es lo que
// "visible = false" hace en Godot. Hacerlo en el OnStart dejaria a las demas
// piezas buscando nodos en un arbol medio apagado, segun el orden en que les
// toque arrancar.
//
// VA ANTES DE `OverlayLayer` en la lista de scripts: el destello del golpe de
// luces tiene que quedar encima del menu.

#include "../Data/TitleBitmap.h"
#include "../Services/GameFlow.h"
#include "../Services/Lighting.h"
#include "../Services/Music.h"
#include "../Services/Pointer.h"
#include "../Services/ScreenFlash.h"
#include "../Services/Settings.h"
#include "../Services/Sfx.h"

#include "Engine/Audio/AudioService.h"
#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/GameTime.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Input/InputService.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiDrawList.h"
#include "Engine/UI/UiService.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace strace;
using namespace anomaly;

namespace {

// Lo que el menu esconde mientras dura. `Crystal` es el ventanal; las luces de
// la sala cuelgan de `RoomLights`.
const char* const kWorldRoots[] = {"MapAnomalyPlayerRoom", "RoomLights", "Outside", "Crystal", "RemasterSala"};

// Los numeros del original (los `@export` de main_menu.gd y de game_intro.gd).
constexpr float kAppearDelay = 1.0f;
constexpr float kTitleReveal = 1.4f;
constexpr float kButtonReveal = 0.6f;
constexpr float kButtonStart = 0.8f;
constexpr float kButtonStagger = 0.22f;
constexpr float kLeaveTitle = 0.6f;
constexpr float kLeaveTitleDelay = 0.15f;
constexpr float kLeaveButton = 0.35f;
constexpr float kLeaveStagger = 0.08f;
constexpr float kDarkHold = 0.8f;
constexpr float kHumDb = -16.0f;
constexpr float kTitleCenter = 0.3f;
constexpr float kButtonsCenter = 0.7f;
constexpr int kButtonSpacing = 15;
constexpr float kFloatPeriod = 4.5f;
// `music.gd`: el archivo esta masterizado muy fuerte.
constexpr float kMusicDb = -14.0f;
constexpr float kMusicFadeIn = 2.5f;
constexpr float kMusicFadeOut = 1.5f;

constexpr int kButtonCount = 3;
const char* const kButtonText[kButtonCount] = {"ENTER THE ANOMALY", "SETTINGS", "ENDINGS"};

const UiColor kIdle{0.5f, 0.5f, 0.53f, 1.0f};
const UiColor kPrimaryIdle{0.72f, 0.72f, 0.74f, 1.0f};
const UiColor kHover{0.96f, 0.95f, 0.92f, 1.0f};
const UiColor kAccent{1.0f, 0.52f, 0.14f, 1.0f};

UiColor Mix(const UiColor& a, const UiColor& b, float t) {
    return UiColor{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1.0f};
}

constexpr int kWarmFrames = 4;

float Clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

// Sine in-out, la curva del titulo.
float EaseSine(float t) { return 0.5f - 0.5f * std::cos(Clamp01(t) * 3.14159265f); }

// `ease(t, -2.0)` de Godot: entrada y salida suaves.
float EaseHover(float t) {
    t = Clamp01(t);
    return t < 0.5f ? 0.5f * std::pow(2.0f * t, 2.0f) : 1.0f - 0.5f * std::pow(2.0f * (1.0f - t), 2.0f);
}

} // namespace

class MainMenu : public IScript {
public:
    void OnStart() override {
        m_wanted = GameFlow::Wanted();
        m_phase = Phase::Off;
        m_time = 0.0f;
        m_hum = 0;
        m_music = 0;
        for (int i = 0; i < kButtonCount; ++i) {
            m_hoverT[i] = 0.0f;
            m_flash[i] = 0.0f;
            m_hovered[i] = false;
        }
        GameFlow::TakeCrtRequest();
        GameFlow::TakeViewCleared();
        if (!m_wanted) {
            GameFlow::Set(GameFlow::Stage::Skipped);
            return;
        }
        GameFlow::Set(GameFlow::Stage::Menu);
        InputService::Actions().BindKey("menu_enter", Key::Enter);
        Log::Info(L"[r7] menu principal: la sala queda oculta hasta ENTER THE ANOMALY");
    }

    void OnDestroy() override {
        if (m_hum) Sfx::Stop(m_hum);
        m_hum = 0;
        if (m_music) AudioService::StopTrack();
        m_music = 0;
        // Una segunda partida dentro del mismo Editor tiene que encontrar el
        // mundo como la escena lo trae.
        if (m_wanted && m_phase != Phase::Off) SetWorldActive(true);
        GameFlow::Set(GameFlow::Stage::Skipped);
    }

    void OnUpdate(float dt) override {
        if (!m_wanted) return;

        // Recien recargada tras un final: ni un fotograma de la sala antes del
        // golpe de luces.
        if (GameFlow::DirectStartPending()) ScreenFlash::Set({0.0f, 0.0f, 0.0f}, 1.0f);

        if (m_phase == Phase::Off) {
            // El primer frame: ya estan todos los OnStart hechos.
            SetWorldActive(false);
            Lighting::SetRoomFactor(0.0f);
            m_phase = Phase::Hidden;
            return;
        }

        m_time += dt;
        if (m_phase == Phase::Hidden && GameFlow::TakeViewCleared()) {
            if (GameFlow::TakeDirectStart()) {
                m_phase = Phase::Gone;
                StartCoroutine(Enter(), gameObject);
                return;
            }
            // `view_cleared`: el monitor salio de cuadro.
            StartMusic();
            m_phase = Phase::Waiting;
            m_time = 0.0f;
        } else if (m_phase == Phase::Waiting && m_time >= kAppearDelay) {
            m_phase = Phase::Appearing;
            m_time = 0.0f;
            Sfx::Play("menu_appear");
        } else if (m_phase == Phase::Appearing && m_time >= kButtonStart + (kButtonCount - 1) * kButtonStagger + kButtonReveal) {
            m_phase = Phase::Idle;
        } else if (m_phase == Phase::Leaving && m_time >= kLeaveTitleDelay + kLeaveTitle) {
            if (m_choice == 0) {
                m_phase = Phase::Gone;
            } else {
                m_phase = Phase::Hidden;
                GameFlow::AskCrt(m_choice == 1 ? GameFlow::CrtRequest::Settings : GameFlow::CrtRequest::Endings);
            }
        }

        if (m_phase == Phase::Waiting || m_phase == Phase::Appearing || m_phase == Phase::Idle ||
            m_phase == Phase::Leaving) {
            // El menu tiene el cursor: nada del mundo se ilumina ni se clica.
            Pointer::BlockThisFrame();
            DrawMenu(dt);
        }
    }

private:
    enum class Phase { Off, Hidden, Waiting, Appearing, Idle, Leaving, Gone };

    // Suena desde la primera vez que el monitor sale de cuadro y sigue igual en
    // SETTINGS/ENDINGS; se va al entrar al juego.
    void StartMusic() {
        if (m_music) return;
        std::wstring path = SceneService::ProjectRoot();
        if (!path.empty() && path.back() != L'/' && path.back() != L'\\') path += L'/';
        m_music = AudioService::PlayTrackFile(path + L"Assets/Audio/MenuMusic.ogg", -60.0f, true);
        if (m_music) AudioService::SetVoiceVolumeDb(m_music, kMusicDb, kMusicFadeIn);
    }

    void SetWorldActive(bool active) {
        for (const char* path : kWorldRoots) {
            if (GameObject* root = FindByPath(SceneService::MutableRoots(), path)) root->active = active;
        }
    }

    // --- Cuanto se ve cada cosa (0..1) ------------------------------------

    float TitleReveal() const {
        if (m_phase == Phase::Waiting) return 0.0f;
        if (m_phase == Phase::Leaving) return 1.0f - EaseSine((m_time - kLeaveTitleDelay) / kLeaveTitle);
        if (m_phase == Phase::Appearing) return EaseSine(m_time / kTitleReveal);
        return 1.0f;
    }

    float ButtonReveal(int i) const {
        if (m_phase == Phase::Waiting) return 0.0f;
        if (m_phase == Phase::Appearing) {
            return Clamp01((m_time - (kButtonStart + i * kButtonStagger)) / kButtonReveal);
        }
        if (m_phase == Phase::Leaving) {
            const float delay = (kButtonCount - 1 - i) * kLeaveStagger;
            return 1.0f - Clamp01((m_time - delay) / kLeaveButton);
        }
        return 1.0f;
    }

    // --- Dibujo -----------------------------------------------------------

    void DrawMenu(float dt) {
        UiDrawList& ui = UiService::Frame();
        const int w = static_cast<int>(UiService::Width());
        const int h = static_cast<int>(UiService::Height());

        // El titulo, flotando de a un pixel entero.
        const int bob = static_cast<int>(std::lround(std::sin(m_time * 6.2831853f / kFloatPeriod) * 1.0f));
        DrawTitle(ui, (w - title::kWidth) / 2,
                  static_cast<int>(h * kTitleCenter) - title::kHeight / 2 + bob, TitleReveal());

        // Los botones, apilados y centrados alrededor de buttons_center.
        const int bh = 12;
        const int block = kButtonSpacing * (kButtonCount - 1) + bh;
        int y = static_cast<int>(h * kButtonsCenter) - block / 2;
        const float cx = InputService::Actions().CursorX();
        const float cy = InputService::Actions().CursorY();
        const bool interactive = m_phase == Phase::Idle;
        bool clicked = false;
        int clickedIndex = -1;

        for (int i = 0; i < kButtonCount; ++i, y += kButtonSpacing) {
            const std::string text = kButtonText[i];
            const int textW = MeasureTextWidth(text);
            const int bw = textW + 28;
            const int bx = (w - bw) / 2;

            const bool over = interactive && cx >= bx && cx < bx + bw && cy >= y - 2 && cy < y + bh + 2;
            if (over && !m_hovered[i]) Sfx::Play("menu_hover");
            m_hovered[i] = over;
            m_hoverT[i] = over ? std::min(m_hoverT[i] + dt * 7.0f, 1.0f) : std::max(m_hoverT[i] - dt * 7.0f, 0.0f);
            m_flash[i] = std::max(m_flash[i] - dt * 3.0f, 0.0f);
            if (over && InputService::Actions().Pressed("pointer_click")) {
                clicked = true;
                clickedIndex = i;
            }

            const float reveal = ButtonReveal(i);
            if (reveal <= 0.0f) continue;
            const float e = EaseHover(m_hoverT[i]);
            UiColor col = Mix(i == 0 ? kPrimaryIdle : kIdle, kHover, e);
            col = Mix(col, kAccent, m_flash[i]);

            const int x0 = bx + 14;
            const int y0 = y + 1;
            ui.AddText(static_cast<float>(x0), static_cast<float>(y0), text, col.WithAlpha(reveal));

            if (e > 0.01f) {
                const int gap = static_cast<int>(std::lround(5.0f + (2.0f - 5.0f) * e));
                const UiColor marker = kAccent.WithAlpha(e * reveal);
                ui.AddText(static_cast<float>(x0 - gap - kGlyphWidth), static_cast<float>(y0), ">", marker);
                ui.AddText(static_cast<float>(x0 + textW + gap), static_cast<float>(y0), "<", marker);
                const int lw = static_cast<int>(std::lround(textW * e / 2.0f)) * 2;
                if (lw > 0) {
                    ui.AddRect(UiRect{static_cast<float>(x0 + (textW - lw) / 2), static_cast<float>(y0 + 7 + 2),
                                      static_cast<float>(lw), 1.0f},
                               marker);
                }
            }
        }

        // ENTER tambien por teclado: el original solo tenia el raton, pero un
        // menu al que no se entra con Enter se siente roto.
        if (interactive && InputService::Actions().Pressed("menu_enter")) {
            clicked = true;
            clickedIndex = 0;
        }

        if (clicked) {
            Sfx::Play("menu_click");
            m_flash[clickedIndex] = 1.0f;
            m_choice = clickedIndex;
            m_phase = Phase::Leaving;
            m_time = 0.0f;
            if (clickedIndex == 0) {
                if (m_music) AudioService::SetVoiceVolumeDb(m_music, -60.0f, kMusicFadeOut);
                StartCoroutine(Enter(), gameObject);
            }
        }
    }

    // `dither_reveal.gdshader`: los pixeles se encienden en orden Bayer 4x4 con
    // algo de ruido, y los que acaban de aparecer brillan en naranja.
    static void DrawTitle(UiDrawList& ui, int left, int top, float progress) {
        if (progress <= 0.0f) return;
        static const int kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
        constexpr float kEdge = 0.12f;
        const float p = progress * (1.0f + kEdge);
        for (const title::Run& run : title::kRuns) {
            const title::Color& c = title::kPalette[run.color];
            const UiColor color{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f};
            const int y = top + run.y;
            if (progress >= 1.0f) {
                ui.AddRect(UiRect{static_cast<float>(left + run.x), static_cast<float>(y),
                                  static_cast<float>(run.n), 1.0f},
                           color);
                continue;
            }
            for (int i = 0; i < run.n; ++i) {
                const int x = left + run.x + i;
                const float noise = std::sin(x * 12.9898f + y * 78.233f) * 43758.5453f;
                const float bayer = (kBayer[(x & 3) + (y & 3) * 4] + 0.5f) / 16.0f;
                const float th = bayer + (noise - std::floor(noise) - bayer) * 0.35f;
                if (th > p) continue;
                ui.AddRect(UiRect{static_cast<float>(x), static_cast<float>(y), 1.0f, 1.0f},
                           th > p - kEdge ? UiColor{1.0f, 0.55f, 0.15f, color.a} : color);
            }
        }
    }

    // --- La entrada -------------------------------------------------------

    Co Enter() {
        // El menu se disuelve (Leaving: ~0,75 s), y despues el negro.
        co_await WaitUntil([this] { return m_phase == Phase::Gone; });
        GameFlow::Set(GameFlow::Stage::Entering);
        co_await WaitSeconds(kDarkHold);

        const bool gentle = Settings::ReduceFlashing();
        // LA SALA SE ENCIENDE TAPADA, Y EL GOLPE VIENE DESPUES.
        //
        // El primer fotograma con la sala activa sube mallas, compila shaders y
        // dibuja todas las sombras: tarda varias veces lo normal. Si el sonido
        // sale ahi, se oye antes de que el destello llegue a la pantalla. Se
        // paga ese coste detras de un negro y el estruendo y el blanco salen
        // juntos en un fotograma ya barato. Las luces van a pleno para que las
        // sombras queden hechas.
        ScreenFlash::Set({0.0f, 0.0f, 0.0f}, 1.0f);
        SetWorldActive(true);
        Lighting::SetRoomFactor(1.0f);
        for (int frame = 0; frame < kWarmFrames; ++frame) co_await NextFrame();
        if (gentle) {
            Lighting::SetRoomFactor(0.0f);
            ScreenFlash::Set({0.0f, 0.0f, 0.0f}, 0.0f);
        } else {
            ScreenFlash::Set({1.0f, 1.0f, 1.0f}, 1.0f);
        }
        Log::Info(std::wstring(L"[r7] entrada al juego") + (gentle ? L" (sin destello)" : L""));
        Sfx::Play("lights_boom");
        Sfx::Play("lights_on", -6.0f);

        if (gentle) {
            // Sin destello: las luces suben en un momento, sin parpadeo.
            for (float t = 0.0f; t < 0.6f; t += GameTime::Delta()) {
                Lighting::SetRoomFactor(EaseSine(t / 0.6f));
                co_await NextFrame();
            }
            Lighting::SetRoomFactor(1.0f);
            StartHum();
        } else {
            co_await Bang();
        }

        // `room_revealed`: la sala es jugable y entra la musica de fondo.
        m_music = 0; // ya fundida: la pista pasa a ser del fondo
        GameFlow::Set(GameFlow::Stage::Playing);
        StartCoroutine(Music::StartBackground(), gameObject);
        Log::Info(L"[r7] sala a la vista");
    }

    // Tiempos alineados con el sonido `lights_on` (tinks en 0,40 y 0,47 s,
    // zumbido desde 0,45 s).
    Co Bang() {
        // Golpe: blanco parejo en TODA la pantalla que se desvanece y deja ver
        // la sala ya encendida.
        Lighting::SetRoomFactor(1.0f);
        co_await WaitSeconds(0.05f);
        co_await ScreenFlash::AlphaTo(0.0f, 0.3f);

        // Dos tirones de los tubos antes de quedar fijos.
        static const float kSteps[][2] = {{0.05f, 1.0f}, {0.04f, 0.15f}, {0.03f, 1.0f}, {0.03f, 0.45f}};
        for (const auto& step : kSteps) {
            Lighting::SetRoomFactor(step[1]);
            co_await WaitSeconds(step[0]);
        }
        Lighting::SetRoomFactor(1.0f);
        StartHum();
    }

    void StartHum() {
        if (m_hum) return;
        // El zumbido de fondo de los fluorescentes. Si todavia no esta
        // sintetizado `Loop` devuelve 0 y simplemente no suena: un zumbido que
        // entra segundos tarde es peor que ninguno.
        m_hum = Sfx::Loop("fluoro_hum", kHumDb);
    }

    bool m_wanted = false;
    Phase m_phase = Phase::Off;
    int m_choice = 0;
    VoiceId m_music = 0;
    float m_time = 0.0f;
    VoiceId m_hum = 0;
    float m_hoverT[kButtonCount] = {};
    float m_flash[kButtonCount] = {};
    bool m_hovered[kButtonCount] = {};
};

STRACE_REGISTER_SCRIPT(MainMenu)

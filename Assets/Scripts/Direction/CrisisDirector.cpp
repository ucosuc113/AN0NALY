// La direccion de la crisis: R6-a (la vigilancia) y R6-d (el derretimiento, la
// purga, el apagado y los seis finales).
//
// Port de `Proyectos godot/AN0MALY/scripts/crisis_director.gd`, el archivo mas
// grande del original (54 KB). Aqui quedo partido en cuatro, como pedia
// `docs/01-arquitectura.md`:
//
//   Core/CrisisWatch    DECIDE cuando empieza un final (la vigilancia)
//   Core/Meltdown       las REGLAS del derretimiento: actos, cadencias, aborto
//   Data/MeltdownTuning los NUMEROS
//   este archivo        la COREOGRAFIA: quien se mueve, cuando, y hacia donde
//
// LOS ESTADOS, los del original:
//
//   Idle         vigilando (CrisisWatch). De aqui salen el congelamiento y el
//                derretimiento.
//   Meltdown     los 175 s de "Kinetic Energy" en tres actos. Se sale
//                estabilizando (el jugador cumplio lo que pide el acto) o por
//                el climax (no lo cumplio).
//   Stabilizing  30 s hasta CATASTROPHE AVERTED, y de vuelta a Idle.
//   Freeze / Climax  las cinematicas de los finales.
//   Ending       la pantalla de restablecimiento.
//
// LA PISTA MANDA. Todo lo del derretimiento esta escrito contra el segundo de
// la pista (`Music::TrackTime`), no contra delta: los golpes al pulso, los
// cambios de acto, los cortes del climax y el ultimo golpe caen donde caen en
// la cancion. Si la imagen se atrasa, la musica no espera.
//
// TRES COSAS QUE NO SON DEL ORIGINAL, y las tres son de este motor:
//
//   - El agujero no se "traga la sala" en el climax: su volumen no puede leer
//     la profundidad de la escena (ver Services/BlackHole.h). Crece hasta donde
//     la prueba de profundidad lo deja ver, y el estallido lo cubre.
//   - Los saltos de pista (purga fallida -> acto II; apagado tardio -> DET_START)
//     mueven el RELOJ y no la cancion (ver Music::ShiftTrackClock).
//   - Despues de un final la escena no se recarga (ver Services/RestoreScreen.h).
//
// QUIEN CONECTA SENALES: nadie. Este script MIRA la consola de emergencia y la
// vigilancia cada frame, por lo mismo que el resto del juego (ver
// Direction/GameRoot.cpp).

#include "../Core/CrisisWatch.h"
#include "../Core/Meltdown.h"
#include "CrisisControl.h"
#include "../Data/CrisisTuning.h"
#include "../Data/MeltdownTuning.h"
#include "../Direction/CineShots.h"
#include "../Services/EndingToast.h"
#include "../Services/GameFlow.h"
#include "../Services/AlertOverlay.h"
#include "../Services/BlackHole.h"
#include "../Services/CinematicBars.h"
#include "../Services/ClampPrompts.h"
#include "../Services/GameWorld.h"
#include "../Services/Hunger.h"
#include "../Services/Lasers.h"
#include "../Services/Lighting.h"
#include "../Services/Monitors.h"
#include "../Services/Music.h"
#include "../Services/OutsidePower.h"
#include "../Services/RestoreScreen.h"
#include "../Services/ScreenFlash.h"
#include "../Services/Settings.h"
#include "../Services/Sfx.h"
#include "../Services/Shield.h"
#include "../Services/Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/GameTime.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Gameplay/Tween.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/Text.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;
using namespace anomaly::meltdown;

namespace {

using BH = BlackHole::Param;

const UiColor kCryoColor{0.55f, 0.9f, 1.0f, 1.0f};
const UiColor kWarnColor{1.0f, 0.72f, 0.2f, 1.0f};
const UiColor kRecoverColor{0.45f, 0.95f, 1.0f, 1.0f};
const UiColor kGreen{0.45f, 1.0f, 0.55f, 1.0f};
const UiColor kAlarmRed{1.0f, 0.25f, 0.2f, 1.0f};

constexpr const wchar_t* kMeltdownTrack = L"Assets/Audio/KineticEnergy.mp3";
// La misma pista empezada en el acto II y en el arranque de la detonacion.
constexpr const wchar_t* kActIITrack = L"Assets/Audio/KineticEnergy_act2.ogg";
constexpr const wchar_t* kDetonationTrack = L"Assets/Audio/KineticEnergy_det.ogg";

const UiColor& ColorFor(CrisisStep step) {
    switch (step) {
        case CrisisStep::Supercooled:
        case CrisisStep::CryoLock:
        case CrisisStep::CryoLockLost: return kCryoColor;
        case CrisisStep::Recovering: return kRecoverColor;
        default: return kWarnColor;
    }
}

DirectX::XMFLOAT3 V3(const float c[3]) { return {c[0], c[1], c[2]}; }
UiColor Ui(const float c[3]) { return UiColor{c[0], c[1], c[2], 1.0f}; }

// La pista llego al segundo `t` (o ya no suena: entonces no hay a quien
// esperar, como el `_at` del original).
Co At(double t) {
    co_await WaitUntil([t] { return !Music::TrackLive() || Music::TrackTime() >= t; });
}

// Un corte de camara AL golpe: se adelanta lo que tarda en taparse.
Co Cut(const char* view, double t) {
    co_await At(t - kCutLead);
    Views::StopDolly();
    Views::GoTo(view);
    co_await At(t);
}

DirectX::XMFLOAT3 RandomDir(std::mt19937& rng) {
    std::uniform_real_distribution<float> d(-1.0f, 1.0f);
    DirectX::XMFLOAT3 v{d(rng), d(rng), d(rng)};
    const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return l > 1e-4f ? DirectX::XMFLOAT3{v.x / l, v.y / l, v.z / l} : DirectX::XMFLOAT3{0, 1, 0};
}

bool Calm() { return Settings::ReduceFlashing(); }

} // namespace

class CrisisDirector : public IScript {
public:
    enum class State { Idle, Freeze, Meltdown, Stabilizing, Climax, Ending };

    void OnStart() override {
        // El estado de un `Scripts.dll` sobrevive a Detener: una segunda
        // partida dentro del mismo Editor tiene que empezar sin nada de la
        // primera.
        GameWorld::Crisis().Reset();
        AlertOverlay::Reset();
        RestoreScreen::Reset();
        EndingToast::Reset();
        m_state = State::Idle;
        m_ticks = 0;
        m_creaks = 0;
        m_purgeSeen = PurgeResult::None;
        m_shutdownSeen = ShutdownResult::None;
        m_siren = 0;
        m_sirenDb = -60.0f;
        GameWorld::Panel().leversUnlocked.Connect(
            [] { Log::Info(L"[r6] la vigilancia de la crisis empieza a mirar"); });
        Log::Info(L"[r6] director de crisis listo (mira desde que se desbloquean las palancas)");
    }

    void OnDestroy() override { StopSiren(); }

    void OnUpdate(float deltaTime) override {
        if (GameFlow::Paused()) return;
        ReactorSim& sim = GameWorld::Sim();
        RestoreScreen::Update(deltaTime);

        // La consola de emergencia va ANTES de la puerta de las palancas: no
        // mira el panel, mira el reactor.
        WatchEmergencyRoom(sim);

        if (GameWorld::Panel().LeversLocked()) return;
        Serve(CrisisControl::Take(), sim);
        CrisisControl::StateName() = StateName();
        // En las vistas de monitor el aviso estorbaria; hoy no hay vistas de
        // monitor en la escena (son de R7), asi que se ve siempre.
        AlertOverlay::SetVisible(true);

        switch (m_state) {
            case State::Idle: Watch(deltaTime, sim); break;
            case State::Meltdown: MeltdownTick(deltaTime, sim); break;
            default: break;
        }
    }

private:
    const char* StateName() const {
        switch (m_state) {
            case State::Idle: return "idle";
            case State::Freeze: return "freeze";
            case State::Meltdown: return "meltdown";
            case State::Stabilizing: return "stabilizing";
            case State::Climax: return "climax";
            case State::Ending: return "ending";
        }
        return "?";
    }

    // Los pedidos de la consola de desarrollo (Direction/CrisisControl.h). Solo
    // se atienden con la crisis quieta, como en el original.
    void Serve(CrisisCommand c, ReactorSim& sim) {
        if (c == CrisisCommand::None) return;
        if (m_state != State::Idle) {
            Log::Warn(L"[dev] la crisis ya esta en curso: el pedido se ignora");
            return;
        }
        GameWorld::Crisis().Reset();
        switch (c) {
            case CrisisCommand::Meltdown: StartMeltdown(false); break;
            case CrisisCommand::Freeze: StartCoroutine(FreezeEnding(), gameObject); break;
            case CrisisCommand::Shutdown:
            case CrisisCommand::Detonation:
                m_state = State::Climax;
                m_shutdownSeen = c == CrisisCommand::Detonation ? ShutdownResult::Detonation : ShutdownResult::Disarm;
                StartCoroutine(c == CrisisCommand::Detonation ? Detonation() : ShutdownSequence(), gameObject);
                break;
            case CrisisCommand::Purge:
                // Una purga que no alcanza: el camino al final violento.
                m_purgeSeen = PurgeResult::Fails;
                sim.Purge(crisis::kPurgeSeconds, false);
                StartCoroutine(PurgeBreak(), gameObject);
                break;
            default: break;
        }
    }

    // --- Vigilancia ---------------------------------------------------------

    void Watch(float deltaTime, ReactorSim& sim) {
        CrisisWatch& watch = GameWorld::Crisis();
        if (!watch.Watching()) return;
        ControlPanel& panel = GameWorld::Panel();
        CrisisInputs in;
        in.temp = sim.temp;
        in.shieldOnline = sim.shieldOnline;
        in.shieldIntegrity = sim.shieldIntegrity;
        in.purged = sim.purged;
        in.quenchHolds = sim.quenchHolds;
        in.fans = panel.Level(Lever::Fans);
        in.shieldCoolant = panel.Level(Lever::Shield);
        in.busy = Views::Cinematic();
        const CrisisOutcome outcome = watch.Tick(deltaTime, in);
        Present(watch.Report());
        if (outcome == CrisisOutcome::Freeze) {
            Log::Info(L"[r6] CONGELAMIENTO alcanzado: empieza el final");
            StartCoroutine(FreezeEnding(), gameObject);
        } else if (outcome == CrisisOutcome::Meltdown) {
            Log::Info(L"[r6] DERRETIMIENTO alcanzado tras " + std::to_wstring(m_creaks) + L" crujidos y " +
                      std::to_wstring(m_ticks) + L" bips");
            StartMeltdown(false);
        }
    }

    void Present(const CrisisReport& report) {
        if (report.title.empty()) {
            // El congelamiento por purga pasa EN SILENCIO: hay un paso con
            // estado y sin cartel.
            if (!AlertOverlay::Title().empty()) AlertOverlay::Clear();
        } else if (report.alert) {
            AlertOverlay::ShowAlert(report.title);
            AlertOverlay::SetDetail(report.detail);
            AlertOverlay::SetHint(report.hint);
            AlertOverlay::SetProgress(report.progress);
        } else {
            AlertOverlay::ShowNotice(report.title, ColorFor(report.step));
            AlertOverlay::SetDetail(report.detail);
            AlertOverlay::SetHint(report.hint);
            AlertOverlay::SetProgress(report.progress);
        }
        Lasers::SetOverloadAll(report.overload);
        if (report.creak) {
            ++m_creaks;
            Sfx::Play("metal_groan", -16.0f, Sfx::Rand(0.7f, 0.95f));
            Views::Shake(crisis::kStrainShake, crisis::kStrainShakeSeconds);
            StartCoroutine(Lighting::Flicker(crisis::kStrainFlicker), gameObject);
        }
        if (report.tick) {
            ++m_ticks;
            Sfx::Play("crt_click", -9.0f, report.tickPitch);
        }
    }

    // --- La sala de emergencia ----------------------------------------------

    void WatchEmergencyRoom(ReactorSim& sim) {
        const EmergencyConsole& console = GameWorld::Emergency();

        if (console.Purged() != PurgeResult::None && m_purgeSeen == PurgeResult::None) {
            m_purgeSeen = console.Purged();
            const bool holds = m_purgeSeen == PurgeResult::Holds;
            sim.Purge(crisis::kPurgeSeconds, holds);
            Views::Shake(0.014f, 1.2f);
            // El escudo se tine de hielo mientras cae el liquido.
            Shield::TintTo({0.7f, 0.92f, 1.0f}, {1.0f, 1.0f, 1.0f}, crisis::kPurgeSeconds * 0.5f);
            Log::Info(std::wstring(L"[r6] purga criogenica a ") + std::to_wstring(static_cast<int>(sim.temp)) +
                      (holds ? L" K: ALCANZA" : L" K: NO alcanza"));
            if (holds) {
                // Alcanza: el nucleo se va al fondo y el congelamiento salta
                // solo en la vigilancia, que mientras tanto se calla.
                if (m_state == State::Meltdown) QuenchMeltdown(sim);
            } else {
                StartCoroutine(PurgeBreak(), gameObject);
            }
        }

        if (console.Shutdown() != ShutdownResult::None && m_shutdownSeen == ShutdownResult::None) {
            m_shutdownSeen = console.Shutdown();
            if (m_state == State::Climax || m_state == State::Ending || m_state == State::Freeze) return;
            const bool late = m_shutdownSeen == ShutdownResult::Detonation;
            Log::Info(std::wstring(L"[r6] APAGADO FORZADO a ") + std::to_wstring(static_cast<int>(sim.temp)) +
                      (late ? L" K: tarde (CORE DETONATION)" : L" K: a tiempo (EMERGENCY SHUTDOWN)"));
            m_state = State::Climax;
            StartCoroutine(late ? Detonation() : ShutdownSequence(), gameObject);
        }
    }

    // No alcanzo: a mitad del golpe el frenazo termico parte la contencion.
    Co PurgeBreak() {
        co_await WaitSeconds(crisis::kPurgeSeconds * 0.55f);
        if (m_state == State::Meltdown) {
            TurnViolent();
        } else if (m_state == State::Idle) {
            StartMeltdown(true);
        }
    }

    // La purga alcanzo con el derretimiento en curso: las reservas lo ahogan.
    // No hay carteles; lo que se nota es que TODO se calla de golpe.
    void QuenchMeltdown(ReactorSim& sim) {
        m_state = State::Idle;
        m_act = 0;
        StartCoroutine(Music::StopTrack(1.2f), gameObject);
        StopSiren();
        Lighting::Alarm(false);
        sim.meltdownEta = -1.0f;
        AlertOverlay::SetCompact(false);
        AlertOverlay::Clear();
        GameWorld::Routing().Stop();
        ClampPrompts::Clear();
        OutsidePower::Emergency(false);
        Lasers::SetOverloadAll(0.0f);
        TweenTo(&sim.meltdown, 0.0f, 6.0f).Trans(Transition::Sine).Start(gameObject);
        GameWorld::Crisis().Reset();
        Log::Info(L"[r6] la purga ahogo el derretimiento");
    }

    void TurnViolent() {
        if (m_violent) return;
        m_violent = true;
        AlertOverlay::FlashBanner("QUENCH FAILURE", 3.0f);
        Views::Shake(0.026f, 1.4f);
        Shield::Flash(1.5f);
        Hunger::Shockwave(2.2f);
        for (Laser* l : Lasers::All()) l->Pulse(2.0f);
        Sfx::Play("glass_shatter", 1.0f, 0.7f);
        Log::Info(L"[r6] el derretimiento se vuelve VIOLENTO (FLASH FREEZE FAILURE)");
    }

    // --- Derretimiento --------------------------------------------------------

    void StartMeltdown(bool violent) {
        ReactorSim& sim = GameWorld::Sim();
        m_state = State::Meltdown;
        m_beat = -1;
        m_violent = violent;
        m_wave = -1;
        m_hunger = 0;
        m_act = 1;
        m_tearT = 0.0f;
        m_burnT = 0.0f;
        // El violento se saltea el acto I: esto ya viene roto de fabrica.
        if (violent) Music::Jump(kActIITrack, kActII, kTrackDb);
        else StartCoroutine(Music::PlayTrack(kMeltdownTrack, kTrackDb), gameObject);
        AlertOverlay::ShowAlert("MELTDOWN", static_cast<float>(kBeat));
        AlertOverlay::SetProgress(-1.0f);
        AlertOverlay::SetCompact(true);
        Lighting::Alarm(true, static_cast<float>(kBeat));
        sim.meltdown = 0.25f;
        GameWorld::Routing().Start();
        OutsidePower::Emergency(true);
        Shield::Flash(1.2f);
        Shield::TintTo({1.0f, 0.35f, 0.3f}, {1.0f, 0.75f, 0.6f}, 20.0f);
        Views::Shake(0.012f, 0.5f);
        Sfx::Play("shield_ignite", 0.0f, 0.6f);
        if (violent) AlertOverlay::FlashBanner("QUENCH FAILURE", 3.0f);
        Log::Info(violent ? L"[r6] derretimiento VIOLENTO: arranca en el acto II"
                          : L"[r6] derretimiento: 175 s hasta el punto de no retorno");
    }

    void MeltdownTick(float delta, ReactorSim& sim) {
        double t = Music::TrackTime();
        if (t < 0.0) return;
        const float m = static_cast<float>(std::clamp(t / kNoReturn, 0.0, 1.0));
        sim.meltdown = 0.25f + 0.75f * m;
        sim.meltdownEta = static_cast<float>(std::max(kNoReturn - t, 0.0));
        const int act = ActAt(t);
        if (act != m_act) {
            m_act = act;
            EnterAct(act);
        }
        // Al que le faltan piezas le va peor que al resto.
        const float ramp = static_cast<float>(std::clamp((t - 6.0) / 120.0, 0.0, 1.0));
        for (Laser* l : Lasers::All()) l->SetOverload(std::clamp(ramp + 0.15f * l->Torn(), 0.0f, 1.0f));
        UpdateSiren(SirenLevel(t));

        // Golpes al pulso: cada compas, cada vez mas fuertes.
        const int beat = static_cast<int>(t / kBeat);
        if (beat != m_beat) {
            m_beat = beat;
            if (beat % 4 == 0) {
                const float k = 0.3f + 0.7f * m;
                Views::Shake(0.003f + 0.006f * k, 0.2f);
                Shield::Ripple(RandomDir(m_rng));
                Shield::Flash(0.3f * k);
                for (Laser* l : Lasers::All()) l->Pulse(0.5f * k);
            } else if (m > 0.5f && beat % 2 == 0) {
                Shield::Ripple(RandomDir(m_rng));
            }
        }

        // Ondas expansivas, cada vez mas seguido.
        if (t >= kWavesFrom) {
            const int bar = static_cast<int>(t / kBar);
            if (bar != m_wave && bar % WaveEveryBars(t) == 0) {
                m_wave = bar;
                Hunger::Shockwave(WaveStrength(t));
            }
        }
        // Piezas que se arranca, con su ventana de rescate. Durante un corte de
        // camara no: el jugador no puede salvar lo que no esta viendo.
        if (t >= kTearFrom && t < kNoReturn - 2.0 && !Views::Cinematic()) {
            m_tearT -= delta;
            if (m_tearT <= 0.0f) {
                m_tearT = TearEvery(t, m_violent);
                TearNext(t, act);
            }
        }
        const auto& pre = PreDevour();
        while (m_hunger < static_cast<int>(pre.size()) && t >= pre[static_cast<size_t>(m_hunger)].t) {
            HungerEvent(pre[static_cast<size_t>(m_hunger)]);
            ++m_hunger;
        }
        // Reles del refrigerante que se van quemando.
        CoolantGrid& routing = GameWorld::Routing();
        if (routing.Active() && t >= kRouteFrom && t < kNoReturn - 2.0) {
            m_burnT -= delta;
            if (m_burnT <= 0.0f) {
                m_burnT = BurnEvery(t, m_violent);
                // En el ultimo acto ya se queman aunque dejen el circuito sin salida.
                if (routing.BurnOne(t >= kActIII).Valid()) {
                    Sfx::Play("breaker_off", -10.0f, Sfx::Rand(0.9f, 1.1f));
                }
            }
        }

        // El jugador lo frena: cada acto pide mas que el anterior.
        AbortInputs in;
        in.violent = m_violent;
        in.purged = sim.purged;
        in.coolant = sim.coolant;
        in.fanRpm = sim.fanRpm;
        in.operationalEmitters = Hunger::OperationalLasers();
        in.latPower = sim.latPower;
        in.diaPower = sim.diaPower;
        const std::string missing = AbortGate(t, in);
        MeltdownOverlay(t, act, missing, sim);
        if (missing.empty() && t < kNoReturn - 1.0) {
            m_state = State::Stabilizing;
            StartCoroutine(Stabilize(), gameObject);
            return;
        }
        if (t >= kNoReturn - kCutLead) {
            m_state = State::Climax;
            StartCoroutine(Climax(), gameObject);
        }
    }

    // Cada acto entra de un golpe, para que se note el escalon.
    void EnterAct(int act) {
        if (act <= 1) return;
        Views::Shake(0.018f, 0.7f);
        Shield::Flash(0.9f);
        Shield::Ripple(RandomDir(m_rng));
        StartCoroutine(Lighting::Flicker(1.0f), gameObject);
        Hunger::Shockwave(act == 2 ? 1.2f : 1.6f);
        Sfx::Play("metal_groan", -2.0f, 0.7f);
        Log::Info(L"[r6] acto " + std::to_wstring(act) + L": " + Utf8ToWide(ActName(act)));
    }

    // Reparte el dano mientras hay partida (empieza por los mas enteros) y
    // remata a los mas rotos en el ultimo acto. Un aspa cada tres tirones.
    void TearNext(double t, int act) {
        ++m_tearN;
        const float window = TearWindow(t);
        if (act >= 2 && m_tearN % 3 == 0) {
            if (GameObject* blade = Hunger::NextBlade()) {
                Hunger::TearBlade(blade, window);
                return;
            }
        }
        if (Laser* l = Hunger::NextTornLaser(act < 3)) Hunger::TearPart(l, window);
    }

    void MeltdownOverlay(double t, int act, const std::string& missing, const ReactorSim& sim) {
        const std::string clock = Clock(sim.meltdownEta);
        AlertOverlay::SetClock(clock);
        AlertOverlay::SetProgress(-1.0f);
        // Los ultimos 20 s se ganaron el cartelon.
        AlertOverlay::SetCompact(t < kNoReturn - 20.0);
        AlertOverlay::ShowAlert(ActName(act), static_cast<float>(kBeat));
        AlertOverlay::SetDetail("POINT OF NO RETURN " + clock);
        const CoolantGrid& routing = GameWorld::Routing();
        AlertOverlay::SetHint(Hint(missing, Views::Cinematic(), ClampPrompts::OffscreenCount(), routing.Active(),
                                   routing.Flow()));
    }

    void HungerEvent(const meltdown::HungerEvent& ev) {
        using K = meltdown::HungerEvent::Kind;
        switch (ev.kind) {
            case K::Wave: Hunger::Shockwave(ev.value); break;
            case K::Laser: Hunger::DevourLaser(Hunger::NextLaser(ev.order)); break;
            case K::Blade: Hunger::DevourBlade(Hunger::NextBlade()); break;
            case K::Prop: {
                const bool crystal = std::string(ev.prop) == "crystal";
                GameObject* node = FindByPath(SceneService::MutableRoots(),
                                              crystal ? "Crystal" : "MapAnomalyPlayerRoom/MonitorIzq");
                Hunger::DevourProp(node, crystal ? 2.4f : 2.6f, crystal ? "glass_shatter" : "spark");
                break;
            }
            case K::Lights: {
                int i = 0;
                for (GameObject* l : Hunger::NextLights(static_cast<int>(ev.value))) {
                    StartCoroutine(DevourLightLater(l, 0.18f * static_cast<float>(i++)), gameObject);
                }
                break;
            }
            case K::All: {
                // Lo que quede, todo de golpe.
                int i = 0;
                for (Laser* l : Lasers::All()) {
                    if (Hunger::Alive(l)) {
                        StartCoroutine(DevourLaserLater(l, 0.15f * static_cast<float>(i++), 1.6f), gameObject);
                    }
                }
                for (GameObject* blade : Hunger::RemainingBlades()) Hunger::DevourBlade(blade, 1.5f);
                break;
            }
        }
    }

    Co DevourLightLater(GameObject* light, float delay) {
        co_await WaitSeconds(delay);
        Hunger::DevourLight(light, 1.3f);
    }

    Co DevourLaserLater(Laser* l, float delay, float fall) {
        co_await WaitSeconds(delay);
        Hunger::DevourLaser(l, fall);
    }

    // La sirena: rafagas de un compas, mas seguidas cada acto. El mezclador no
    // deja cambiar el volumen de una voz que suena, asi que una rafaga es
    // ENCENDER el bucle y el silencio es apagarlo (el original las funde a
    // 45 dB/s, que se oye casi igual que un corte).
    void UpdateSiren(float db) {
        if (db <= -50.0f) {
            StopSiren();
            return;
        }
        if (m_siren != 0 && std::fabs(db - m_sirenDb) < 0.5f) return;
        StopSiren();
        m_siren = Sfx::Loop("siren", db);
        m_sirenDb = db;
    }

    void StopSiren() {
        Sfx::Stop(m_siren);
        m_siren = 0;
        m_sirenDb = -60.0f;
    }

    // --- Estabilizacion -------------------------------------------------------

    Co Stabilize() {
        ReactorSim& sim = GameWorld::Sim();
        m_act = 0;
        AlertOverlay::SetCompact(false);
        GameWorld::Routing().Stop();
        StartCoroutine(Music::StopTrack(3.0f), gameObject);
        StopSiren();
        sim.meltdownEta = -1.0f;
        AlertOverlay::ShowNotice("STABILIZING", kRecoverColor);
        AlertOverlay::SetHint("");
        AlertOverlay::SetProgress(0.0f);
        Lighting::Alarm(false);
        Shield::TintTo({0.35f, 0.8f, 1.0f}, {0.7f, 0.95f, 1.0f}, 6.0f);
        Lasers::SetOverloadAll(0.0f);
        Hunger::RestoreAll();
        OutsidePower::Emergency(false);
        Sfx::Play("shield_ignite", -4.0f, 1.3f);
        TweenTo(&sim.meltdown, 0.0f, 8.0f).Trans(Transition::Sine).Start(gameObject);
        TweenTo(&sim.stabilizing, 1.0f, 4.0f).Start(gameObject);
        Log::Info(L"[r6] el jugador lo freno: estabilizando");
        const float total = crisis::kStabilizeTime;
        for (float elapsed = 0.0f; elapsed < total; elapsed += GameTime::Delta()) {
            char buf[48];
            std::snprintf(buf, sizeof buf, "FIELD STABLE IN %d", static_cast<int>(std::ceil(total - elapsed)));
            AlertOverlay::SetDetail(buf);
            AlertOverlay::SetProgress(elapsed / total);
            co_await NextFrame();
        }
        TweenTo(&sim.stabilizing, 0.0f, 3.0f).Start(gameObject);
        AlertOverlay::ShowNotice("CATASTROPHE AVERTED", kGreen);
        AlertOverlay::SetDetail("");
        AlertOverlay::SetProgress(-1.0f);
        Unlock("averted");
        CrisisWatch& watch = GameWorld::Crisis();
        watch.Reset();
        watch.Hold(kStabilizeCooldown);
        m_state = State::Idle;
        co_await WaitSeconds(4.0f);
        if (m_state == State::Idle && watch.Report().title.empty()) AlertOverlay::Clear();
    }

    // --- Climax y explosion ---------------------------------------------------

    Co Climax() {
        ReactorSim& sim = GameWorld::Sim();
        Views::SetCinematic(true);
        AlertOverlay::SetCompact(false);
        AlertOverlay::Clear();
        // Se acabaron los rescates: de aca en adelante manda la camara.
        ClampPrompts::Clear();
        sim.meltdownEta = 0.0f;
        Log::Info(L"[r6] PUNTO DE NO RETORNO: el climax");
        co_await Cut("Window", kNoReturn);
        // Contador en cero: los monitores pierden los datos, uno tras otro.
        StartCoroutine(FailMonitors(0.12f), gameObject);
        StartCoroutine(CinematicBars::Show("CONTAINMENT FAILURE"), gameObject);
        CinematicBars::SetCaption("POINT OF NO RETURN", kAlarmRed);
        // El agujero negro "inhala": se encoge y todo se apaga un instante.
        BlackHole::SetAlive(false);
        BlackHole::To(BH::SphereRadius, BlackHole::SphereRadius() * 0.7f, 3.0f, Transition::Sine);
        BlackHole::To(BH::DiscBrightness, 0.6f, 3.0f);
        for (Laser* l : Lasers::All()) l->SetBeam(0.2f, 2.0f);
        Views::Dolly({0.0f, 0.0f, -0.25f}, 3.5f);

        // Climax: el escudo estalla y el agujero negro se expande.
        co_await Cut(kCineCenter, kClimaxT);
        CinematicBars::SetCaption("SHIELD COLLAPSE", kAlarmRed);
        Shield::Shatter();
        StartCoroutine(ClimaxHungerCo(), gameObject);
        Sfx::Play("glass_shatter", 2.0f);
        Sfx::Play("shield_ignite", 3.0f, 0.5f);
        Views::Shake(0.02f, 0.8f);
        for (Laser* l : Lasers::All()) {
            l->SetOverload(1.0f);
            l->SetBeam(2.5f, 0.3f);
            l->SetBeamStop(0.0f);
        }
        // El disco manda: crece mucho mas que la esfera, se engrosa, se vuelve
        // opaco y compacto y se inclina hacia la camara, girando furioso.
        const float growT = static_cast<float>(kFinalHit - kClimaxT - 5.0);
        BlackHole::KillTweens();
        BlackHole::To(BH::SphereRadius, 0.22f, growT, Transition::Quad, Easing::In);
        BlackHole::To(BH::DiscRadius, 2.2f, growT, Transition::Sine, Easing::Out);
        BlackHole::To(BH::DiscInnerRatio, 1.7f, 3.0f);
        BlackHole::To(BH::DiscFalloff, 0.5f, 3.0f);
        BlackHole::To(BH::DiscThicknessRatio, 0.075f, 4.0f);
        BlackHole::To(BH::DiscBrightness, 1.5f, 4.0f);
        BlackHole::To(BH::DiscOpacity, 1.0f, 4.0f);
        BlackHole::To(BH::Bend, 1.6f, static_cast<float>(kFinalHit - kClimaxT));
        BlackHole::To(BH::Turbulence, 0.6f, 2.0f);
        BlackHole::To(BH::FilamentWidth, 0.75f, 2.0f);
        BlackHole::To(BH::FilamentContrast, 2.0f, 2.0f);
        BlackHole::To(BH::FilamentFlatten, 0.6f, 2.0f);
        BlackHole::To(BH::NoiseDetail, 6.0f, 2.0f);
        BlackHole::To(BH::RingContrast, 0.4f, 2.0f);
        BlackHole::To(BH::Doppler, 0.8f, 2.0f);
        BlackHole::To(BH::SwirlSpeed, 7.0f, 8.0f);
        TiltBy(0.3f, 6.0f);
        BlackHole::ColdTo({1.0f, 0.1f, 0.35f}, 0.0f);
        BlackHole::HotTo({1.0f, 0.8f, 0.55f}, 0.0f);
        StartCoroutine(ShakeOnBeats(kClimaxT, kFinalHit), gameObject);

        const char* shots[] = {kCineWide, "Room", kCineLow, "Window", "Room", "Room"};
        const char* captions[] = {"GRAVITATIONAL RUNAWAY", "", "EVENT HORIZON EXPANDING", "", "", "IT'S HERE"};
        for (int i = 0; i < 6; ++i) {
            co_await Cut(shots[i], kClimaxT + kBar * (i + 1));
            if (captions[i][0]) CinematicBars::SetCaption(captions[i], kAlarmRed);
        }
        // El horizonte llega a la sala: primero el disco la arrasa y al final la
        // esfera se la come.
        BlackHole::KillTweens();
        const float left = static_cast<float>(std::max(kFinalHit - 0.35 - Music::TrackTime(), 0.5));
        BlackHole::To(BH::SphereRadius, 3.2f, left, Transition::Expo, Easing::In);
        BlackHole::To(BH::DiscRadius, 30.0f, left, Transition::Cubic, Easing::In);
        BlackHole::To(BH::DiscInnerRatio, 1.35f, left);
        BlackHole::To(BH::DiscFalloff, 0.3f, left);
        BlackHole::To(BH::DiscBrightness, 2.0f, left);
        BlackHole::To(BH::SwirlSpeed, 12.0f, left);

        // Ultimo golpe: implosion y explosion.
        co_await At(kFinalHit - 0.35);
        BlackHole::KillTweens();
        BlackHole::To(BH::SphereRadius, 0.0005f, 0.35f, Transition::Expo, Easing::In);
        BlackHole::To(BH::DiscRadius, 0.02f, 0.35f, Transition::Expo, Easing::In);
        Sfx::Play("implosion");
        co_await At(kFinalHit);
        StartCoroutine(Explosion(false), gameObject);
        StopSiren();
        Lighting::Alarm(false);
        co_await WaitSeconds(2.5f);
        co_await CinematicBars::Hide();
        Unlock(MeltdownEnding(m_violent, false));
        co_await WaitSeconds(1.0f);
        m_state = State::Ending;
        co_await RestoreScreen::Play("EVENT HORIZON BREACH");
    }

    Co ClimaxHungerCo() {
        for (const auto& ev : ClimaxHunger()) {
            co_await At(ev.t);
            if (m_state != State::Climax) co_return;
            HungerEvent(ev);
        }
    }

    Co FailMonitors(float stagger) {
        for (Powerable* screen : Monitors::All()) {
            screen->Fail();
            co_await WaitSeconds(stagger);
        }
    }

    void TiltBy(float fraction, float seconds) {
        BlackHole::To(BH::TiltX, BlackHole::Value(BH::TiltX) + kDiscTilt[0] * fraction, seconds, Transition::Sine);
        BlackHole::To(BH::TiltY, BlackHole::Value(BH::TiltY) + kDiscTilt[1] * fraction, seconds, Transition::Sine);
        BlackHole::To(BH::TiltZ, BlackHole::Value(BH::TiltZ) + kDiscTilt[2] * fraction, seconds, Transition::Sine);
    }

    Co ShakeOnBeats(double from, double to) {
        int b = static_cast<int>(std::ceil(from / kBeat));
        while (b * kBeat < to) {
            co_await At(b * kBeat);
            if (m_state != State::Climax) co_return;
            const float k = static_cast<float>(std::clamp((b * kBeat - from) / (to - from), 0.0, 1.0));
            Views::Shake(0.006f + 0.02f * k, 0.25f);
            for (Laser* l : Lasers::All()) l->Pulse(0.6f + k);
            ++b;
        }
    }

    // `violent` = la de CORE DETONATION: mas larga, mas fuerte, y pasa por rojo
    // antes de irse a negro.
    Co Explosion(bool violent) {
        const bool calm = Calm();
        Sfx::Play("explosion", 4.0f);
        if (violent) {
            Sfx::Play("explosion", 2.0f, 0.6f);
            Sfx::Play("shield_ignite", 4.0f, 0.35f);
        }
        Views::Shake(violent ? 0.05f : 0.03f, violent ? 2.6f : 1.5f);
        BlackHole::Hide();
        ScreenFlash::Set({1.0f, 0.95f, 0.85f}, calm ? 0.6f : 1.0f);
        co_await WaitSeconds(violent ? 0.6f : 0.25f);
        co_await ScreenFlash::To({1.0f, 0.45f, 0.2f}, 1.0f, violent ? 1.0f : 0.8f);
        if (violent) co_await ScreenFlash::To({0.55f, 0.05f, 0.02f}, 1.0f, 1.0f);
        co_await ScreenFlash::To({0.0f, 0.0f, 0.0f}, 1.0f, 1.4f);
    }

    Co MicroFlash(float amount) {
        const float a = amount * (Calm() ? 0.3f : 1.0f);
        ScreenFlash::Set({1.0f, 0.9f, 0.75f}, a);
        co_await ScreenFlash::AlphaTo(0.0f, 0.22f + 0.25f * amount);
    }

    // --- Congelamiento --------------------------------------------------------

    Co FreezeEnding() {
        ReactorSim& sim = GameWorld::Sim();
        m_state = State::Freeze;
        AlertOverlay::SetCompact(false);
        AlertOverlay::Clear();
        Views::SetCinematic(true);
        StartCoroutine(Music::StopBackground(2.5f), gameObject);
        Sfx::Play("cryo_freeze");
        Views::GoTo(kCineCenter);
        StartCoroutine(CinematicBars::Show("CRYOGENIC LOCK"), gameObject);
        Views::Dolly({0.0f, 0.0f, -0.2f}, 16.0f);
        TweenTo(&sim.frozen, 1.0f, 7.0f).Trans(Transition::Sine).Start(gameObject);
        Shield::TintTo({0.8f, 0.95f, 1.0f}, {1.0f, 1.0f, 1.0f}, 5.0f);
        Shield::DensityTo(0.9f, 6.0f);
        int i = 0;
        for (Laser* l : Lasers::All()) {
            l->SetBeam(0.0f, 1.5f + 0.4f * static_cast<float>(i++));
            l->SetLightScale(0.05f, 4.0f);
        }
        co_await WaitSeconds(3.5f);
        CinematicBars::SetCaption("CORE TEMPERATURE 0.3 K", kCryoColor);
        co_await WaitSeconds(4.5f);
        // Colapso suave.
        BlackHole::SetAlive(false);
        CinematicBars::SetCaption("SINGULARITY COLLAPSING", kCryoColor);
        Sfx::Play("implosion", -4.0f, 0.7f);
        BlackHole::To(BH::DiscRadius, 0.02f, 4.0f, Transition::Quad, Easing::In);
        BlackHole::To(BH::SphereRadius, 0.0005f, 4.5f, Transition::Quad, Easing::In);
        BlackHole::To(BH::DiscBrightness, 0.3f, 4.0f);
        Shield::CompressTo(1.0f, 4.5f);
        co_await WaitSeconds(4.5f);
        BlackHole::Hide();
        Shield::Flash(1.2f);
        Shield::BrightnessTo(0.0f, 2.0f);
        CinematicBars::SetCaption("SINGULARITY NEUTRALIZED", kGreen);
        co_await WaitSeconds(2.5f);
        Unlock("freeze");
        co_await WaitSeconds(2.0f);
        co_await CinematicBars::Hide();
        m_state = State::Ending;
        co_await RestoreScreen::Play("CRYOGENIC COLLAPSE");
    }

    // --- Apagado de emergencia ------------------------------------------------

    // Comun a los dos apagados: se cae la instalacion entera.
    void PowerDown(float laserFade, float outsideSeconds) {
        Views::SetCinematic(true);
        AlertOverlay::SetCompact(false);
        AlertOverlay::Clear();
        ClampPrompts::Clear();
        GameWorld::Routing().Stop();
        StopSiren();
        Lighting::Alarm(false);
        BlackHole::SetAlive(false);
        Sfx::Play("breaker_off", 2.0f, 0.6f);
        for (Laser* l : Lasers::All()) {
            l->SetBeam(0.0f, laserFade);
            l->SetLightScale(0.0f, laserFade * 2.3f);
            l->SetOverload(0.0f);
        }
        StartCoroutine(OutsidePower::ShutDown(outsideSeconds), gameObject);
        StartCoroutine(Lighting::Blackout(), gameObject);
    }

    std::vector<Laser*> Laterals() const {
        std::vector<Laser*> out;
        const auto& all = Lasers::All();
        const int n = std::min(kLateralCount, static_cast<int>(all.size()));
        for (int i = 0; i < n; ++i) out.push_back(all[static_cast<size_t>(i)]);
        return out;
    }

    Co ShutdownSequence() {
        ReactorSim& sim = GameWorld::Sim();
        StartCoroutine(Music::StopTrack(2.5f), gameObject);
        StartCoroutine(Music::StopBackground(2.0f), gameObject);
        sim.meltdownEta = -1.0f;
        StartCoroutine(CinematicBars::Show("EMERGENCY SHUTDOWN"), gameObject);

        // 1. Se cae todo. Queda el agujero negro como unica luz de la sala.
        CinematicBars::SetCaption("FACILITY POWER // OFFLINE", kWarnColor);
        PowerDown(0.6f, 2.5f);
        TweenTo(&sim.meltdown, 0.0f, 3.0f).Start(gameObject);
        co_await WaitSeconds(1.4f);
        Views::Shake(0.012f, 0.7f);
        co_await WaitSeconds(1.4f);
        Views::GoTo("Window");
        co_await WaitSeconds(1.4f);

        // 2. Los laterales vuelven solos, en naranja: ya no contienen nada.
        const UiColor light = Ui(kShutdownLight);
        CinematicBars::SetCaption("LATERAL ARRAY // MANUAL OVERRIDE", light);
        for (Laser* l : Laterals()) {
            l->Recolor(V3(kShutdownDeep), V3(kShutdownMid), V3(kShutdownHot), V3(kShutdownLight));
            l->SetLightScale(1.5f, 0.7f);
            l->ChargeUp(1.7f, 0.9f);
            l->Pulse(1.4f);
            Sfx::Play("plasma_ignite", -3.0f, 0.75f);
            Views::Shake(0.006f, 0.25f);
            co_await WaitSeconds(0.45f);
        }
        co_await WaitSeconds(1.2f);

        // 3. Disparan sobre el horizonte.
        CinematicBars::SetCaption("DISINTEGRATION SEQUENCE", light);
        for (Laser* l : Laterals()) {
            l->SetBeamStop(0.0f);
            l->Fire(BlackHole::Center(), 2.8f, 0.22f);
            Sfx::Play("beam_fire", 1.0f, 0.65f);
            Views::Shake(0.014f, 0.35f);
            co_await WaitSeconds(0.28f);
        }
        Sfx::Play("shield_ignite", 2.0f, 0.5f);
        Views::Shake(0.02f, 0.9f);

        // 4. El disco se deshilacha y la lente deja de curvar la luz: no se
        //    encoge ni se apaga, se DESARMA.
        BlackHole::To(BH::Turbulence, 1.0f, 9.0f);
        BlackHole::To(BH::NoiseDetail, 14.0f, 9.0f);
        BlackHole::To(BH::FilamentWidth, 0.05f, 8.0f);
        BlackHole::To(BH::FilamentContrast, 8.0f, 6.0f);
        BlackHole::To(BH::FilamentFlatten, 0.0f, 6.0f);
        BlackHole::To(BH::RingContrast, 1.0f, 6.0f);
        BlackHole::To(BH::DiscOpacity, 1.1f, 3.0f);
        BlackHole::To(BH::DiscBrightness, 2.6f, 4.0f);
        BlackHole::To(BH::SwirlSpeed, 5.0f, 9.0f);
        BlackHole::To(BH::SpiralTightness, 0.2f, 9.0f);
        BlackHole::To(BH::Bend, 0.0f, 10.0f);
        BlackHole::ColdTo(V3(kShutdownLight), 5.0f);
        BlackHole::HotTo(V3(kShutdownHot), 5.0f);

        // 5. La nube: el horizonte revienta en fragmentos, cada vez mas.
        const char* shots[] = {kCineCenter, kCineWide, "Window", kCineLow};
        for (int i = 0; i < 8; ++i) {
            Hunger::Disintegrate(0.4f + 0.11f * i, V3(kShutdownLight));
            for (Laser* l : Laterals()) l->Pulse(0.8f + 0.12f * i);
            Views::Shake(0.008f + 0.002f * i, 0.4f);
            if (i == 2) CinematicBars::SetCaption("EVENT HORIZON // LOSING COHESION", light);
            if (i == 5) CinematicBars::SetCaption("CONTAINMENT FIELD // DISPERSING", light);
            if (i % 3 == 2) Views::GoTo(shots[(i / 3) % 4]);
            co_await WaitSeconds(1.1f);
        }

        // 6. El golpe final: el horizonte se va entero en la nube. Nunca se lo
        //    ve encogerse: desaparece tapado por sus restos.
        Hunger::Disintegrate(2.4f, V3(kShutdownHot));
        Hunger::Disintegrate(1.8f, V3(kShutdownLight));
        Sfx::Play("implosion", 1.0f, 0.55f);
        Views::Shake(0.03f, 1.4f);
        co_await WaitSeconds(0.35f);
        BlackHole::Hide();
        for (Laser* l : Laterals()) {
            l->SetBeam(0.0f, 1.2f);
            l->SetLightScale(0.25f, 2.0f);
        }
        co_await WaitSeconds(2.6f);
        CinematicBars::SetCaption("SINGULARITY DISPERSED", CinematicBars::OkColor());
        Sfx::Play("cryo_freeze", -6.0f, 0.6f);
        co_await WaitSeconds(3.2f);
        Unlock("shutdown");
        co_await WaitSeconds(1.6f);
        co_await CinematicBars::Hide();
        m_state = State::Ending;
        co_await RestoreScreen::Play("EMERGENCY SHUTDOWN");
    }

    // --- Core detonation -------------------------------------------------------

    // El apagado tirado tarde. Arranca IGUAL que el bueno - para que el jugador
    // crea por un momento que llego a tiempo - pero el nucleo se come el
    // disparo, los laterales revientan por realimentacion y el intento de
    // destruirlo es lo que lo enciende.
    Co Detonation() {
        ReactorSim& sim = GameWorld::Sim();
        const bool calm = Calm();
        sim.meltdownEta = 0.0f;
        // La pista salta a DET_START, haya o no derretimiento sonando: toda la
        // secuencia cae en tiempos fijos de "Kinetic Energy".
        Music::Jump(kDetonationTrack, kDetStart, kTrackDb);
        const std::vector<Laser*> laterals = Laterals();

        // 1. El intento: se cae la instalacion.
        Views::SetCinematic(true);
        StartCoroutine(CinematicBars::Show("EMERGENCY SHUTDOWN"), gameObject);
        CinematicBars::SetCaption("FACILITY POWER // OFFLINE", kWarnColor);
        PowerDown(0.5f, 2.0f);
        Views::Shake(0.012f, 0.6f);
        Views::GoTo("Window");

        co_await At(kDetStart + 2.0);
        const UiColor light = Ui(kShutdownLight);
        CinematicBars::SetCaption("LATERAL ARRAY // MANUAL OVERRIDE", light);
        for (Laser* l : laterals) {
            l->Recolor(V3(kShutdownDeep), V3(kShutdownMid), V3(kShutdownHot), V3(kShutdownLight));
            l->SetLightScale(1.5f, 0.6f);
            l->ChargeUp(1.7f, 0.8f);
            l->Pulse(1.4f);
            Sfx::Play("plasma_ignite", -3.0f, 0.75f);
            Views::Shake(0.006f, 0.25f);
            co_await WaitSeconds(0.4f);
        }

        co_await At(kDetStart + 4.0);
        CinematicBars::SetCaption("DISINTEGRATION SEQUENCE", light);
        for (Laser* l : laterals) {
            l->SetBeamStop(0.0f);
            l->Fire(BlackHole::Center(), 2.8f, 0.22f);
            Sfx::Play("beam_fire", 1.0f, 0.65f);
            Views::Shake(0.014f, 0.3f);
            co_await WaitSeconds(0.25f);
        }
        Hunger::Disintegrate(0.5f, V3(kShutdownLight));
        // Por un segundo parece que funciona.
        BlackHole::To(BH::Turbulence, 0.9f, 1.6f);
        BlackHole::To(BH::FilamentContrast, 6.0f, 1.6f);
        BlackHole::ColdTo(V3(kShutdownLight), 1.6f);

        // 2. No funciona: en vez de soltar la luz, la curva mas.
        co_await At(kDetStart + 5.6);
        BlackHole::KillTweens();
        CinematicBars::SetCaption("CORE MASS ABOVE LIMIT", kAlarmRed);
        Sfx::Play("metal_groan", 2.0f, 0.55f);
        Views::GoTo(kCineCenter);
        BlackHole::To(BH::Bend, 2.0f, 2.4f, Transition::Quad, Easing::In);
        BlackHole::To(BH::DiscBrightness, 2.4f, 2.4f);
        BlackHole::To(BH::SwirlSpeed, 9.0f, 2.4f);
        BlackHole::To(BH::Turbulence, 0.3f, 1.2f);
        BlackHole::HotTo({1.0f, 0.97f, 0.9f}, 2.0f);
        for (Laser* l : laterals) {
            l->Pulse(2.5f);
            l->Spark(1.2f);
        }
        Views::Shake(0.016f, 1.0f);

        co_await At(kDetStart + 6.8);
        CinematicBars::SetCaption("ENERGY ABSORBED // FEEDBACK", kAlarmRed);
        for (Laser* l : laterals) {
            l->SetOverload(1.0f);
            l->ChargeUp(3.0f, 0.8f);
            l->Spark(1.6f);
        }
        Sfx::Play("shield_ignite", 2.0f, 0.45f);
        Views::Shake(0.022f, 1.2f);

        // 3. NO_RETURN: los laterales revientan por la realimentacion.
        co_await At(kNoReturn);
        StartCoroutine(CinematicBars::Show("CORE DETONATION"), gameObject);
        CinematicBars::SetCaption("LATERAL ARRAY // DESTROYED", kAlarmRed);
        int i = 0;
        for (Laser* l : laterals) {
            if (Hunger::Alive(l)) {
                StartCoroutine(DevourLaserLater(l, 0.1f * static_cast<float>(i++), 1.2f), gameObject);
            }
        }
        Hunger::Shockwave(2.2f);
        Hunger::Disintegrate(1.2f, V3(kShutdownHot));
        StartCoroutine(FailMonitors(0.08f), gameObject);
        StartCoroutine(MicroFlash(0.55f), gameObject);
        Sfx::Play("explosion", -2.0f, 1.3f);
        Views::Shake(0.034f, 1.4f);
        Shield::Flash(2.0f);
        // Y despues, el vacio: todo se hunde un instante antes del golpe.
        BlackHole::KillTweens();
        BlackHole::To(BH::SphereRadius, BlackHole::SphereRadius() * 0.55f, 3.0f, Transition::Expo, Easing::In);
        BlackHole::To(BH::DiscRadius, BlackHole::DiscRadius() * 0.6f, 3.0f, Transition::Expo, Easing::In);
        BlackHole::To(BH::DiscBrightness, 0.35f, 3.0f);
        for (Laser* l : Lasers::All()) l->SetBeam(0.0f, 1.0f);
        co_await At(kNoReturn + 1.2);
        CinematicBars::SetCaption("", kAlarmRed);
        Views::Dolly({0.0f, 0.0f, -0.3f}, 2.2f);

        // 4. CLIMAX_T: la ignicion. El agujero negro revienta hacia afuera.
        co_await Cut(kCineCenter, kClimaxT);
        BlackHole::KillTweens();
        CinematicBars::SetCaption("CORE IGNITION", kAlarmRed);
        Shield::Shatter();
        StartCoroutine(ClimaxHungerCo(), gameObject);
        StartCoroutine(MicroFlash(0.9f), gameObject);
        Sfx::Play("explosion", 3.0f, 0.7f);
        Sfx::Play("glass_shatter", 3.0f);
        Sfx::Play("shield_ignite", 4.0f, 0.4f);
        Views::Shake(0.04f, 1.6f);
        Hunger::Shockwave(2.8f);
        Hunger::Disintegrate(2.2f, {1.0f, 0.95f, 0.8f});
        Hunger::Disintegrate(1.6f, V3(kShutdownMid));
        for (Laser* l : Lasers::All()) l->SetOverload(1.0f);
        BlackHole::ColdTo({1.0f, 0.32f, 0.05f}, 0.0f);
        BlackHole::HotTo({1.0f, 0.98f, 0.92f}, 0.0f);
        const float burstT = static_cast<float>(kFinalHit - kClimaxT - 4.0);
        BlackHole::To(BH::SphereRadius, 0.3f, burstT, Transition::Quad, Easing::In);
        BlackHole::To(BH::DiscRadius, 3.5f, burstT * 0.6f, Transition::Expo, Easing::Out);
        BlackHole::To(BH::DiscBrightness, 3.0f, 1.0f);
        BlackHole::To(BH::DiscOpacity, 1.1f, 1.0f);
        BlackHole::To(BH::DiscThicknessRatio, 0.12f, 3.0f);
        BlackHole::To(BH::Turbulence, 1.0f, 2.0f);
        BlackHole::To(BH::NoiseDetail, 12.0f, 3.0f);
        BlackHole::To(BH::FilamentContrast, 7.0f, 2.0f);
        BlackHole::To(BH::RingContrast, 1.0f, 2.0f);
        BlackHole::To(BH::Doppler, 1.0f, 2.0f);
        BlackHole::To(BH::SwirlSpeed, 14.0f, 6.0f);
        BlackHole::To(BH::Bend, 2.6f, burstT);
        TiltBy(0.5f, 5.0f);
        StartCoroutine(DetonationBeats(kClimaxT, kFinalHit), gameObject);

        // Cortes cada medio compas: la mitad del tiempo por plano que el
        // derretimiento normal.
        const char* shots[] = {kCineWide, "Window", kCineLow, "Room",   kCineCenter, kCineWide,
                               kCineLow,  "Window", "Room",   kCineCenter, "Room"};
        for (int s = 0; s < 11; ++s) {
            co_await Cut(shots[s], kClimaxT + kBar * 0.5 * (s + 2));
            if (s == 0) CinematicBars::SetCaption("GRAVITATIONAL RUNAWAY", kAlarmRed);
            if (s == 3) CinematicBars::SetCaption("HORIZON UNBOUND", kAlarmRed);
            if (s == 6) CinematicBars::SetCaption("IT IS NOT COLLAPSING", kAlarmRed);
            if (s == 8) CinematicBars::SetCaption("IT IS IGNITING", kAlarmRed);
        }

        // 5. La llamarada llega a la sala: alla el horizonte se TRAGA la sala,
        //    aca la QUEMA.
        BlackHole::KillTweens();
        const float left = static_cast<float>(std::max(kFinalHit - 0.5 - Music::TrackTime(), 0.5));
        BlackHole::To(BH::DiscRadius, 45.0f, left, Transition::Expo, Easing::In);
        BlackHole::To(BH::SphereRadius, 1.2f, left, Transition::Expo, Easing::In);
        BlackHole::To(BH::DiscInnerRatio, 1.2f, left);
        BlackHole::To(BH::DiscFalloff, 0.25f, left);
        BlackHole::To(BH::DiscBrightness, 4.0f, left);
        BlackHole::To(BH::SwirlSpeed, 20.0f, left);

        // 6. Sin implosion: el ultimo golpe es luz. Se funde a blanco ANTES del
        //    golpe y el estallido lo sostiene.
        co_await At(kFinalHit - 0.5);
        ScreenFlash::Set({1.0f, 0.97f, 0.9f}, 0.0f);
        StartCoroutine(ScreenFlash::AlphaTo(calm ? 0.75f : 1.0f, 0.5f), gameObject);
        Sfx::Play("implosion", 2.0f, 1.4f);
        co_await At(kFinalHit);
        BlackHole::KillTweens();
        co_await Explosion(true);
        co_await WaitSeconds(1.0f);
        co_await CinematicBars::Hide();
        Unlock("detonation");
        co_await WaitSeconds(1.0f);
        m_state = State::Ending;
        co_await RestoreScreen::Play("CORE DETONATION");
    }

    Co DetonationBeats(double from, double to) {
        int b = static_cast<int>(std::ceil(from / kBeat));
        while (b * kBeat < to - 1.5) {
            co_await At(b * kBeat);
            if (m_state != State::Climax) co_return;
            const float k = static_cast<float>(std::clamp((b * kBeat - from) / (to - from), 0.0, 1.0));
            Views::Shake(0.012f + 0.03f * k, 0.3f);
            Shield::Flash(0.4f + k);
            if (b % 4 == 0) {
                Hunger::Shockwave(1.4f + 1.2f * k);
                Hunger::Disintegrate(0.8f + 1.4f * k, b % 8 == 0 ? DirectX::XMFLOAT3{1.0f, 0.95f, 0.8f}
                                                                  : V3(kShutdownMid));
                StartCoroutine(MicroFlash(0.25f + 0.3f * k), gameObject);
            } else if (b % 2 == 0 && k > 0.4f) {
                Hunger::Disintegrate(0.5f + k, V3(kShutdownLight));
            }
            ++b;
        }
    }

    // --- Ayudas ---------------------------------------------------------------

    void Unlock(const char* id) {
        const bool fresh = GameWorld::UnlockEnding(id);
        Log::Info(std::wstring(L"[r6] FINAL: ") + Utf8ToWide(id) + (fresh ? L" (nuevo)" : L" (ya visto)"));
        if (fresh) Sfx::Play("ending_unlock");
    }

    State m_state = State::Idle;
    int m_ticks = 0;
    int m_creaks = 0;
    PurgeResult m_purgeSeen = PurgeResult::None;
    ShutdownResult m_shutdownSeen = ShutdownResult::None;

    // El derretimiento.
    bool m_violent = false;
    int m_beat = -1;
    int m_wave = -1;
    int m_hunger = 0;
    int m_act = 0;
    int m_tearN = 0;
    float m_tearT = 0.0f;
    float m_burnT = 0.0f;
    VoiceId m_siren = 0;
    float m_sirenDb = -60.0f;
    std::mt19937 m_rng{4711};
};

STRACE_REGISTER_SCRIPT(CrisisDirector)

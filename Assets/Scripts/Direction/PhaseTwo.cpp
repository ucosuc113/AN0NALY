// Fase 2 (boton 02): el escudo gravitatorio, sincronizado con "Interfacing".
// Port de `Proyectos godot/AN0MALY/scripts/phase_two.gd`.
//
// La pista va a ~100 BPM: un compas cada 2,4 s y el bombo en el primer tiempo
// de cada compas desde 10,68 s. TODO se agenda por el segundo de la pista (ver
// PhaseClock.h), no por esperas acumuladas, porque los cortes caen en los
// golpes y un desfase de medio compas se oye antes de verse.
//
//   1,08   intro: franjas, "PHASE 02 // GRAVITY SHIELD"; los emisores cargan
//   5,88   aparece la semilla de energia en el centro
//   10,68  bombos: disparan los laterales, uno por golpe
//   20,28  corte al centro: disparan los diagonales, se teje la reticula
//   29,88  reticula completa; ondas en cada golpe
//   39,48  corte a la sala: los monitores enlazan el escudo
//   44,28  corte al monitor central
//   49,08  suben los agudos: IGNICION
//   58,68  plano general: el campo se estabiliza
//   68,28  corte al centro; 75,48 convergencia
//   77,88  climax: escudo estable
//   82,68  salen las franjas, vuelta al panel; la musica queda de fondo
//
// QUE SE VE DE ESTO HOY, Y QUE NO
//
// El escudo no tiene su reticula ni sus ondas: son parametros de un shader por
// instancia y el motor no los tiene (la explicacion entera esta en
// `Services/Shield.h`). Lo que SI se ve es todo lo demas, que es la mayor parte
// de la cinematica: los cortes, el empuje de camara, las sacudidas en cada
// golpe, la semilla creciendo de 4 a 24 cm, el escudo comprimiendose, los siete
// emisores respondiendo con su luz y sus anillos, el exterior bajando al 45% y
// los monitores enganchando la telemetria.
//
// Las llamadas de lo que no se ve se quedan escritas (`Shield::BuildTo`,
// `Shield::Ripple`) y hacen lo unico que pueden hacer hoy, que es llevar la
// cuenta. Es a proposito: el dia que el motor tenga material por instancia, el
// trabajo es pintar - no volver a averiguar en que compas iba cada onda.

#include "../Services/Sfx.h"
#include "../Services/CinematicBars.h"
#include "../Services/GameWorld.h"
#include "../Services/Lasers.h"
#include "../Services/Lighting.h"
#include "../Services/Music.h"
#include "../Services/Shield.h"
#include "../Services/Views.h"
#include "CineShots.h"
#include "PhaseClock.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/Text.h"

#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;

namespace {

constexpr int kPhase = 2;

// Los numeros del original (sus const y sus @export).
constexpr double kBar = 2.4;
constexpr double kFirstBar = 1.08;
constexpr double kKicksFrom = 10.68;
// Lo que tarda un corte rapido en tapar la pantalla. Aqui no hay tapado todavia
// -el corte es seco, ver Services/Views.h- pero el adelanto se conserva: es lo
// que hace que la imagen nueva llegue EN el golpe y no despues.
constexpr double kCutLead = 0.23;

constexpr const wchar_t* kTrackPath = L"Assets/Audio/Interfacing.mp3";
constexpr float kTrackVolumeDb = -7.0f;
constexpr float kBackgroundVolumeDb = -22.0f;

// Las vistas de la cinematica. Los tres planos alrededor del escudo se
// registran al arrancar (ver CineShots.h, que la fase 3 comparte); las otras
// son marcadores de la escena.
constexpr const char* kCinematicView = "Window";
constexpr const char* kMonitorsView = "Room";
constexpr const char* kMonitorView = "MonitorCentral";
constexpr const char* kReturnView = "Panel";

double Bar(int n) { return kFirstBar + n * kBar; }

UiColor Ignition() { return UiColor{1.0f, 0.52f, 0.14f, 1.0f}; }

void Caption(const char* text) { CinematicBars::SetCaption(text, CinematicBars::TextColor()); }

void PulseAll(float amount) {
    for (Laser* laser : Lasers::All()) laser->Pulse(amount);
}

void BeamAll(float power, float seconds) {
    for (Laser* laser : Lasers::All()) laser->SetBeam(power, seconds);
}

// EL CORTE, QUE NO ES SOLO UN GoTo.
//
// El original espera hasta `t - CUT_LEAD`, mata el empuje de camara y cambia de
// vista, y despues espera hasta `t`. Los dos tramos importan: el primero es lo
// que hace que la imagen nueva este puesta cuando llega el golpe, y el segundo
// es lo que deja a quien llama sincronizado con el compas y no con el corte.
//
// El corte al monitor central cae en una vista que todavia no existe: la
// registra el propio monitor cuando se le pueda medir el cristal, y eso es R7
// (`info_monitor.gd` pone la camara a la distancia exacta a la que la pantalla
// mide 128 pixeles de ancho). Mientras tanto se usa la de la sala, que es desde
// donde los tres monitores se ven: se pierde el primer plano, no se pierde el
// compas.
//
// `clock` va por puntero y no capturado: una corrutina de este proyecto vive
// mas que la llamada que la creo, asi que lo que necesite tiene que llegarle
// por parametro.
Co Cut(PhaseClock* clock, const char* view, double at) {
    co_await clock->At(at - kCutLead);
    Views::StopDolly();
    const bool exists = Views::Has(view);
    if (!exists) {
        Log::Info(L"[r5] todavia no hay vista '" + Utf8ToWide(view) + L"'; se usa la de la sala");
    }
    Views::GoTo(exists ? view : kMonitorsView);
    co_await clock->At(at);
}

Co Sequence(const GameObject* owner) {
    ControlPanel& panel = GameWorld::Panel();
    ReactorSim& sim = GameWorld::Sim();
    PhaseClock clock;

    // La pista primero: el reloj de todo lo que sigue es el suyo. `PlayTrack`
    // se espera porque el relevo del fondo tarda (se desvanece, se para, entra
    // la pista) y hasta que no vuelve no hay segundo cero que preguntar.
    co_await Music::PlayTrack(kTrackPath, kTrackVolumeDb);
    clock.Start();
    Log::Info(clock.OnTrack() ? L"[r5] fase 2: sincronizada con la pista"
                              : L"[r5] fase 2: sin pista, por cronometro");

    // Dos frames, como el original: da tiempo a que el stream entregue su
    // primer bloque antes de preguntarle la hora.
    co_await WaitFrames(2);

    Views::SetCinematic(true);
    Views::GoTo(kCinematicView);
    StartCoroutine(Lighting::DimForShield(6.0f), owner);
    for (Laser* laser : Lasers::All()) laser->ChargeUp(1.0f, 6.0f);

    // --- Intro ------------------------------------------------------------
    co_await clock.At(kFirstBar);
    // Se lanza y sigue: las franjas tardan en abrirse y el compas no espera.
    StartCoroutine(CinematicBars::Show("PHASE 02 // GRAVITY SHIELD"), owner);
    Views::Dolly({0.0f, 0.03f, -0.25f}, 9.0f);

    co_await clock.At(Bar(2));
    Shield::Show();
    Shield::SeedTo(0.04f, 0.6f, 1.5f);

    co_await clock.At(Bar(3));
    Caption("FIELD EMITTERS // SYNC");

    // --- A: los laterales disparan con el bombo ----------------------------
    const std::vector<Laser*>& lateral = Lasers::Lateral();
    for (size_t i = 0; i < lateral.size(); ++i) {
        co_await clock.At(kKicksFrom + static_cast<double>(i) * kBar);
        // El haz hacia el escudo, con su golpe.
        lateral[i]->Fire(Shield::Center(), 1.4f);
        Shield::SeedTo(0.06f + 0.025f * static_cast<float>(i),
                       0.8f + 0.1f * static_cast<float>(i), 0.3f);
        Views::Shake(0.004f, 0.18f);
    }
    co_await clock.At(kKicksFrom + 3 * kBar);
    for (Laser* laser : lateral) laser->Pulse(1.2f);
    Shield::SeedTo(0.14f, 1.2f, 0.35f);
    Shield::Flash(0.6f);
    Views::Shake(0.006f, 0.25f);
    Caption("LATERAL LOCK");

    // --- B: los diagonales tejen la reticula -------------------------------
    co_await Cut(&clock, kCineCenter, Bar(8));
    Caption("DIAGONAL ARRAY // LATTICE");
    const std::vector<Laser*>& diagonal = Lasers::Diagonal();
    for (size_t i = 0; i < diagonal.size(); ++i) {
        co_await clock.At(Bar(8 + static_cast<int>(i)));
        diagonal[i]->Fire(Shield::Center(), 1.2f);
        Shield::BuildTo(0.25f * static_cast<float>(i + 1), 1.4f);
        Shield::Ripple();
        Shield::SeedTo(0.15f + 0.01f * static_cast<float>(i), 1.3f, 0.25f);
        Views::Shake(0.003f, 0.15f);
    }
    co_await clock.At(Bar(12));
    Caption("LATTICE 100%");
    Shield::Flash(0.8f);
    PulseAll(1.0f);
    Shield::DensityTo(0.12f, 4.0f);
    for (int k : {13, 14, 15}) {
        co_await clock.At(Bar(k));
        Shield::Ripple();
        PulseAll(0.6f);
    }
    co_await clock.At(Bar(16) - 1.2);
    Views::Dolly({0.0f, 0.0f, -0.15f}, 6.0f);

    // --- Telemetria ---------------------------------------------------------
    co_await Cut(&clock, kMonitorsView, Bar(16));
    Caption("TELEMETRY // SHIELD LINK");
    // EL MOMENTO EN QUE LA SIMULACION SE ENTERA. Va aqui y no al final: los
    // monitores dibujan el escudo leyendo estos dos, asi que el corte a la sala
    // tiene que encontrarlos ya encendidos o la telemetria enlaza con un hueco.
    sim.shieldForming = true;
    sim.shieldOnline = true;
    Shield::DensityTo(0.25f, 6.0f);
    co_await Cut(&clock, kMonitorView, Bar(18));

    // --- C: ignicion --------------------------------------------------------
    co_await Cut(&clock, kCinematicView, Bar(20));
    CinematicBars::SetCaption("SHIELD IGNITION", Ignition());
    Shield::Flash(1.8f);
    Shield::DensityTo(0.75f, 0.6f);
    Shield::SeedTo(0.2f, 1.6f, 0.4f);
    PulseAll(1.6f);
    BeamAll(1.3f, 0.3f);
    Views::Shake(0.012f, 0.5f);
    Sfx::Play("shield_ignite");
    for (int k : {21, 22, 23}) {
        co_await clock.At(Bar(k));
        Shield::Ripple();
        Shield::Flash(0.5f);
        PulseAll(0.8f);
        Views::Shake(0.004f, 0.15f);
    }

    // --- D: el campo se estabiliza ------------------------------------------
    co_await Cut(&clock, kCineWide, Bar(24));
    Caption("STABILIZING FIELD");
    Views::Dolly({0.12f, -0.05f, -0.2f}, 11.0f);
    BeamAll(0.9f, 2.0f);
    Shield::DensityTo(0.55f, 4.0f);
    for (int k : {26, 28}) {
        co_await clock.At(Bar(k));
        Shield::Ripple();
        PulseAll(0.5f);
    }
    co_await Cut(&clock, kCineLow, Bar(28) + kBar * 0.5);
    co_await clock.At(Bar(30));
    Shield::Ripple();
    co_await clock.At(Bar(31));
    Caption("CONVERGENCE");
    // Tension: todo sube hacia el climax.
    for (Laser* laser : Lasers::All()) {
        laser->SetBeam(1.8f, static_cast<float>(kBar));
        laser->ChargeUp(1.3f, static_cast<float>(kBar));
    }
    Shield::DensityTo(0.85f, static_cast<float>(kBar));
    Shield::SeedTo(0.24f, 2.0f, static_cast<float>(kBar));

    // --- Climax -------------------------------------------------------------
    co_await Cut(&clock, kCineCenter, Bar(32));
    Shield::Flash(2.0f);
    PulseAll(2.0f);
    Views::Shake(0.014f, 0.6f);
    Sfx::Play("shield_ignite", 2.0f, 0.8f);
    Shield::DensityTo(0.6f, 3.0f);
    Shield::SeedTo(0.16f, 1.1f, 2.0f);
    for (Laser* laser : Lasers::All()) {
        laser->SetBeam(0.7f, 2.5f);
        laser->ChargeUp(1.1f, 3.0f);
    }
    sim.shieldForming = false;
    CinematicBars::SetCaption("SHIELD STABLE", CinematicBars::OkColor());

    co_await clock.At(Bar(34));
    co_await CinematicBars::Hide();
    Views::StopDolly();
    Views::SetCinematic(false);
    // La pista NO se para: baja y sigue sonando de fondo hasta que termina
    // sola, y entonces `Music` devuelve el fondo. Es el `duck_track` del
    // original, y es lo que hace que la vuelta al panel no sea un silencio.
    StartCoroutine(Music::Duck(kBackgroundVolumeDb, 4.0f), owner);
    Views::GoTo(kReturnView);
    panel.CompletePhase(kPhase);
    Log::Info(L"[r5] fase 2 completa");
}

} // namespace

class PhaseTwo : public IScript {
public:
    void OnStart() override {
        ControlPanel& panel = GameWorld::Panel();

        // Esta fase la completa su secuencia, no el temporizador.
        panel.RegisterPhase(kPhase);
        panel.phaseStarted.Connect([this](int phase) {
            if (phase != kPhase) return;
            StartCoroutine(Sequence(gameObject), gameObject);
        });

        // Las vistas se registran aqui y no en la secuencia, por lo mismo que
        // el original lo hace con `call_deferred`: hay que esperar a que la
        // escena este montada, y el OnStart de un script ya lo esta. Hacerlo al
        // apretar el boton funcionaria igual y esconderia un fallo - que el
        // escudo no este en la escena se sabria recien a mitad de la fase.
        //
        // Quien VACIA el registro es la direccion, en su Reset: si lo hiciera
        // cada fase, la fase 3 borraria los planos de la 2 al arrancar.
        RegisterShieldShots();

        Log::Info(L"[r5] secuencia de la fase 2 registrada");
    }
};

STRACE_REGISTER_SCRIPT(PhaseTwo)

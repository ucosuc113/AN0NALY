// Fase 3 (boton 03): la singularidad, sincronizada con "Singularity". Port de
// `Proyectos godot/AN0MALY/scripts/phase_three.gd`.
//
// La pista va a ~140 BPM: un compas cada 1,714 s. Sube desde el silencio, tiene
// una seccion fuerte, un corte, golpes de bajo enormes y un DROP electrico en
// 58,55 s - ahi nace el agujero negro. Todo se agenda por el segundo de la
// pista (ver PhaseClock.h).
//
//   0,0    corte a la sala; APAGON en cascada durante la subida (todo menos
//          los emisores, que quedan tenues)
//   5,0    corte al ventanal: se apaga el exterior por filas
//   10,0   seccion fuerte: compresion gravitatoria (el escudo se achica, los
//          haces al maximo, la semilla crece)
//   31,0   masa critica: la semilla implosiona y se apaga
//   39,6   vuelve la musica: aparece el horizonte de sucesos
//   43,5 / 45,25 / 47,25   golpes de bajo: el horizonte crece
//   48,5   acrecion: el disco empieza a girar y a formarse
//   58,55  DROP: nace la singularidad; cortes rapidos cada dos compases
//   79,1   "SINGULARITY STABLE"; 82,5 vuelta al panel y vuelve la sala
//
// EL AGUJERO NEGRO YA ESTA (R3, 2026-09-25)
//
// Cuando esto se escribio, los cuatro momentos que lo tocan -la aparicion del
// horizonte, los tres golpes que lo hacen crecer, la acrecion y el DROP- pasaban
// de largo con todo lo demas, porque un script no podia animar un material y el
// agujero negro no es otra cosa que parametros animados.
//
// `SceneService::Materials()` lo abrio, asi que ahora estan cableados y la
// secuencia hace lo que hace el original. Lo unico suyo que no se porta es el
// modo `draw_over_everything`, que es del final que R6 todavia no trajo (ver
// `Services/BlackHole.h`).
//
// EL ESCUDO SE QUEDA COMPRIMIDO Y LA SALA VUELVE AL 75%. Las dos cosas son del
// original y las dos son permanentes: desde aqui hasta el final del juego, el
// exterior esta apagado.

#include "../Services/Sfx.h"
#include "../Services/CinematicBars.h"
#include "../Services/GameWorld.h"
#include "../Services/Lasers.h"
#include "../Services/BlackHole.h"
#include "../Services/Lighting.h"
#include "../Services/Music.h"
#include "../Services/Shield.h"
#include "../Services/Views.h"
#include "CineShots.h"
#include "PhaseClock.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/Text.h"

#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;

namespace {

constexpr int kPhase = 3;

// Los numeros del original. El compas sale del tempo: 140 BPM en 4/4.
constexpr double kBar = 60.0 / 140.0 * 4.0; // 1,714286 s
constexpr double kDrop = 58.55;
constexpr double kCutLead = 0.23;

constexpr const wchar_t* kTrackPath = L"Assets/Audio/Singularity.mp3";
constexpr float kTrackVolumeDb = -6.0f;
constexpr float kBackgroundVolumeDb = -20.0f;

constexpr const char* kWindowView = "Window";
constexpr const char* kRoomView = "Room";
constexpr const char* kMonitorView = "MonitorCentral";
constexpr const char* kReturnView = "Panel";

UiColor Ignition() { return UiColor{1.0f, 0.52f, 0.14f, 1.0f}; }

void Caption(const char* text) { CinematicBars::SetCaption(text, CinematicBars::TextColor()); }

void PulseAll(float amount) {
    for (Laser* laser : Lasers::All()) laser->Pulse(amount);
}

void BeamAll(float power, float seconds) {
    for (Laser* laser : Lasers::All()) laser->SetBeam(power, seconds);
}

// `beam_stop` del original: los haces se cortan antes del centro para no
// atravesar el horizonte. Estuvo anotado como pendiente desde R5-b; llego con
// R6-c, que es cuando el emisor aprendio a cortar su haz.
void BeamStopAll(float meters) {
    for (Laser* laser : Lasers::All()) laser->SetBeamStop(meters);
}

// El mismo corte que la fase 2: adelantarse lo que tarda en taparse la
// pantalla, cambiar de vista, y devolver el control EN el golpe. Y la misma
// caida a la vista de la sala cuando el plano pedido todavia no existe - el del
// monitor central lo registra el propio monitor, y eso es R7.
Co Cut(PhaseClock* clock, const char* view, double at) {
    co_await clock->At(at - kCutLead);
    Views::StopDolly();
    const bool exists = Views::Has(view);
    if (!exists) {
        Log::Info(L"[r5] todavia no hay vista '" + Utf8ToWide(view) + L"'; se usa la de la sala");
    }
    Views::GoTo(exists ? view : kRoomView);
    co_await clock->At(at);
}

// Ondas y golpes cada `every` compases entre dos tiempos. Es el `_on_bars` del
// original y, como alli, se LANZA en vez de esperarse: corre en paralelo con
// los cortes de camara de esos mismos veinte segundos. Esperarlo dejaria la
// camara quieta durante toda la compresion.
//
// El `clock` que recibe vive en el armazon de `Sequence`, que sigue suspendida
// todo este rato, asi que el puntero es bueno mientras esto corre - y esto
// termina en el segundo 31, mucho antes que ella. Lo que lo hace seguro de
// verdad es que las dos cuelgan del MISMO dueno: al Detener, el planificador
// DESTRUYE los armazones en vez de reanudarlos, asi que este no llega a mirar
// un `clock` que ya no esta.
Co OnBars(PhaseClock* clock, double from, double to, int every) {
    int i = 0;
    double t = from;
    while (t < to) {
        co_await clock->At(t);
        Shield::Ripple();
        PulseAll(0.6f + 0.1f * static_cast<float>(i % 3));
        ++i;
        t += kBar * every;
    }
}

// La implosion de la semilla: el brillo se va en 5 s y el tamano en 5,5, cada
// uno con su curva. Son dos tweens en paralelo del original, y las curvas
// importan - las dos son "in", asi que la semilla se apaga despacio y al final
// se derrumba, que es lo que hace que parezca que algo la esta tragando.
//
// No se puede pedir con `Shield::SeedTo`, que mueve las dos con la misma
// duracion y la misma curva. Se hace con los dos ejes sueltos, que es justo el
// caso para el que la fachada se quedo corta.
//
// No se espera, igual que en el original: los cinco segundos de la implosion
// corren mientras la camara sigue empujando y la cinematica llega a su corte
// siguiente.
void Implode() {
    Shield::SeedEnergyTo(0.0f, 5.0f, Transition::Quad, Easing::In);
    Shield::SeedSizeTo(0.02f, 5.5f, Transition::Expo, Easing::In);
    Shield::DensityTo(0.3f, 5.0f);
}

// Donde esta el centro del escudo, que es donde nace el agujero negro. Se
// pregunta a la escena en vez de guardarse un numero: el escudo se puede mover
// en el Editor, y un agujero negro que aparece cinco centimetros al lado del
// sitio donde acaba de implosionar la semilla rompe el unico truco de esta
// secuencia.
DirectX::XMFLOAT3 ShieldCenter() {
    const GameObject* shield = FindByPath(SceneService::Roots(), "Outside/GravityShield");
    if (!shield) return {0.0f, 0.0f, 0.0f};
    return ComputeWorldPoint(*shield);
}

// El relevo del DROP: 1,6 s despues, manda la simulacion.
Co GiveControlToSim() {
    co_await WaitSeconds(1.6f);
    BlackHole::SetAlive(true);
}

Co Sequence(const GameObject* owner) {
    ControlPanel& panel = GameWorld::Panel();
    ReactorSim& sim = GameWorld::Sim();
    PhaseClock clock;

    co_await Music::PlayTrack(kTrackPath, kTrackVolumeDb);
    clock.Start();
    Log::Info(clock.OnTrack() ? L"[r5] fase 3: sincronizada con la pista"
                              : L"[r5] fase 3: sin pista, por cronometro");
    co_await WaitFrames(2);

    Views::SetCinematic(true);
    Views::GoTo(kRoomView);

    // --- Apagon -------------------------------------------------------------
    co_await clock.At(0.9);
    StartCoroutine(CinematicBars::Show("PHASE 03 // SINGULARITY"), owner);

    co_await clock.At(1.8);
    // Se lanza: el apagon dura unos cuatro segundos y el corte al ventanal cae
    // a los cinco, o sea encima. Esperarlo haria que el corte llegara tarde y
    // la sala se apagara fuera de plano.
    StartCoroutine(Lighting::Blackout(), owner);

    co_await Cut(&clock, kWindowView, 5.0);
    Caption("POWER REROUTE // ALL SYSTEMS");
    Views::Dolly({0.0f, 0.02f, -0.2f}, 5.0f);

    // --- Compresion gravitatoria --------------------------------------------
    co_await Cut(&clock, kCineCenter, 10.0);
    Caption("GRAVITATIONAL COMPRESSION");
    Shield::CompressTo(0.8f, 21.0f);
    Shield::SeedTo(0.26f, 2.2f, 21.0f);
    Shield::DensityTo(0.75f, 6.0f);
    BeamAll(1.5f, 2.0f);
    StartCoroutine(OnBars(&clock, 10.0, 31.0, 2), owner);

    co_await Cut(&clock, kCineWide, 17.0);
    Views::Dolly({0.1f, -0.04f, -0.2f}, 7.0f);
    co_await Cut(&clock, kCineLow, 24.0);
    Views::Dolly({0.0f, 0.05f, -0.25f}, 7.0f);

    // --- Masa critica: la semilla implosiona ---------------------------------
    co_await Cut(&clock, kCineCenter, 31.0);
    Caption("CRITICAL MASS");
    Views::Dolly({0.0f, 0.0f, -0.35f}, 8.0f);
    BeamAll(0.35f, 3.0f);
    Implode();
    sim.singularityForming = true;

    // --- Horizonte de sucesos ------------------------------------------------
    co_await clock.At(39.6);
    // NACE EL HORIZONTE, justo donde estaba la semilla. El original lo coloca
    // en el ancla -el centro del escudo- y no en un sitio fijo, y eso importa:
    // la semilla acaba de implosionar ahi, asi que lo que el jugador ve es una
    // cosa convirtiendose en la otra.
    BlackHole::Prepare(ShieldCenter());
    BlackHole::SphereRadiusTo(0.012f, 0.0f);
    Shield::SeedTo(0.0f, 0.0f, 0.2f);
    Shield::Flash(0.9f);
    PulseAll(1.2f);
    Views::Shake(0.005f, 0.3f);
    CinematicBars::SetCaption("EVENT HORIZON DETECTED", Ignition());
    BeamAll(1.0f, 0.5f);
    BeamStopAll(0.07f);

    // Los tres golpes de bajo, y cada uno agranda el horizonte. La curva es
    // Back/Out -se pasa y vuelve- que es lo que hace que crezca de un golpe en
    // vez de inflarse.
    const double kHits[] = {43.5, 45.25, 47.25};
    const float kHitRadius[] = {0.016f, 0.022f, 0.03f};
    for (int i = 0; i < 3; ++i) {
        co_await clock.At(kHits[i]);
        BlackHole::SphereRadiusTo(kHitRadius[i], 0.35f, Transition::Back, Easing::Out);
        Shield::Ripple();
        Shield::Flash(0.6f);
        PulseAll(1.0f);
        Views::Shake(kHits[i] > 47.0 ? 0.008f : 0.005f, 0.35f);
        Sfx::Play("beam_fire", -4.0f, 0.6f);
    }

    // --- Acrecion -------------------------------------------------------------
    co_await Cut(&clock, kWindowView, 48.5);
    Caption("ACCRETION");
    // EL DISCO SE FORMA: diez segundos creciendo, abriendose y acelerando a la
    // vez. Son cuatro tweens en paralelo del original, cada uno con su curva -
    // el brillo y el giro entran con Quad/In, o sea despacio al principio y
    // disparados al final, que es lo que lleva el ojo hasta el DROP.
    BlackHole::SwirlSpeedTo(0.4f, 0.0f);
    BlackHole::DiscRadiusTo(0.28f, 10.0f, Transition::Sine, Easing::InOut);
    BlackHole::DiscOpacityTo(0.18f, 10.0f);
    BlackHole::DiscBrightnessTo(0.8f, 10.0f, Transition::Quad, Easing::In);
    BlackHole::SwirlSpeedTo(2.2f, 10.0f);
    BeamAll(1.6f, 9.0f);

    co_await Cut(&clock, kCineCenter, 53.0);
    Views::Dolly({0.0f, 0.0f, -0.3f}, 5.5f);
    co_await clock.At(kDrop - 1.2);
    Shield::CompressTo(1.0f, 1.2f);

    // --- DROP: nace la singularidad -------------------------------------------
    co_await clock.At(kDrop);
    // NACE LA SINGULARIDAD. Los cuatro valores se ponen DE GOLPE y el brillo
    // vuelve desde ahi: el destello es la diferencia entre 6,0 y 2,2, y con un
    // tween desde abajo no habria destello ninguno.
    BlackHole::SphereRadiusTo(0.034f, 0.0f);
    BlackHole::DiscRadiusTo(0.42f, 0.0f);
    BlackHole::DiscOpacityTo(0.42f, 0.0f);
    BlackHole::DiscBrightnessTo(6.0f, 0.0f);
    BlackHole::DiscBrightnessTo(2.2f, 1.5f, Transition::Back, Easing::Out);
    Shield::Flash(2.0f);
    Shield::CompressTo(0.35f, 3.0f);
    PulseAll(2.0f);
    Views::Shake(0.016f, 0.7f);
    Sfx::Play("shield_ignite", 3.0f, 0.7f);
    CinematicBars::SetCaption("SINGULARITY BORN", Ignition());
    BeamAll(0.8f, 2.0f);
    BeamStopAll(0.36f);
    // El escudo le cede el protagonismo al agujero negro.
    Shield::DensityTo(0.3f, 8.0f);
    sim.singularityForming = false;
    sim.singularityOnline = true;
    // Y 1,6 s despues le pasa el mando a la simulacion. El retraso es del
    // original y hace falta: sin el, el conductor empieza a corregir el tamano
    // y el brillo en el mismo frame del destello y se lo come.
    StartCoroutine(GiveControlToSim(), owner);

    // Cortes rapidos cada dos compases. El ultimo (79,1 s) termina en el primer
    // plano del agujero negro.
    const char* kShots[] = {kWindowView, kCineWide, kRoomView, kMonitorView, kCineLow, kCineCenter};
    for (int i = 0; i < 6; ++i) {
        co_await Cut(&clock, kShots[i], kDrop + kBar * 2 * (i + 1));
        if (i < 4) {
            PulseAll(0.9f);
            Shield::Ripple();
        }
    }

    co_await clock.At(79.1);
    CinematicBars::SetCaption("SINGULARITY STABLE", CinematicBars::OkColor());

    co_await clock.At(82.5);
    co_await CinematicBars::Hide();
    Views::StopDolly();
    Views::SetCinematic(false);
    StartCoroutine(Music::Duck(kBackgroundVolumeDb, 4.0f), owner);
    Views::GoTo(kReturnView);
    // La sala vuelve al 75%, y solo la sala: el exterior se quedo apagado y asi
    // sigue hasta el final del juego. Se lanza porque el panel tiene que
    // desbloquear las palancas ya - no despues de que terminen de parpadear
    // cinco tubos.
    StartCoroutine(Lighting::RoomOn(0.75f), owner);
    panel.CompletePhase(kPhase);
    Log::Info(L"[r5] fase 3 completa");
}

} // namespace

class PhaseThree : public IScript {
public:
    void OnStart() override {
        ControlPanel& panel = GameWorld::Panel();
        panel.RegisterPhase(kPhase);
        panel.phaseStarted.Connect([this](int phase) {
            if (phase != kPhase) return;
            StartCoroutine(Sequence(gameObject), gameObject);
        });

        // Los mismos tres planos que la fase 2. Se registran aqui tambien, y no
        // se da por hecho que la 2 ya corrio: ver CineShots.h.
        RegisterShieldShots();
        Log::Info(L"[r5] secuencia de la fase 3 registrada");
    }
};

STRACE_REGISTER_SCRIPT(PhaseThree)

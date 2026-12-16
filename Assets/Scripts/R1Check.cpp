// R1 (el panel jugable), comprobado en dos mitades.
//
// LA PRIMERA MITAD no necesita nada: `ControlPanel` y `ReactorSim` no incluyen
// el motor, asi que se construyen aqui mismo, se les da delta a mano y se mira
// lo que sale. Eso es todo el valor de que el dominio no dependa del motor: una
// partida entera se simula en microsegundos y sin GPU.
//
// Estas comprobaciones VIVEN AQUI Y NO EN Tools/CoreTests solo porque el juego
// todavia no tiene como construir un binario propio (ver el final de
// docs/01-arquitectura.md). El dia que `Tests/` exista, esta mitad se muda tal
// cual, sin tocar una linea - que es justo la prueba de que la frontera esta
// bien puesta.
//
// LA SEGUNDA MITAD si necesita frames, escena y GPU, y es la que no se puede
// escribir de otra forma: que los siete marcadores de la escena de verdad
// (`PhaseButton` x3, `LeverHandle` x4) se hayan enganchado, que la palanca
// mueva la malla del mango cuando el nivel cambia, y que las vistas de camara
// lleven al panel. Un riel mal medido no es un error en ninguna parte: es una
// palanca que se mueve 2 cm de mas, y solo se ve moviendola.
//
//     Editor.exe "<proyecto>.strproj" --play --frames 600
//
// y se busca FALLA en %LOCALAPPDATA%\STRACE\logs\Editor.log.

#include "Core/ControlPanel.h"
#include "Core/ReactorSim.h"
#include "Data/PanelLayout.h"
#include "Data/PanelTuning.h"
#include "Services/GameWorld.h"
#include "Services/MeshPoints.h"
#include "Services/Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Project.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/Raycast.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/UI/UiService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"
#include "Engine/Text.h"

#include <algorithm>
#include <iterator>
#include <cmath>
#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;

namespace {

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[r1] OK   " : L"[r1] FALLA ") + what + L"  -  " + detail);
}

// Los nombres que el juego muestra (ButtonStateName, ReactorStatusName) son
// UTF-8 y el log es ancho. Una sobrecarga en vez de un Utf8ToWide en cada
// llamada: son treinta llamadas y el ruido se nota.
void Check(const wchar_t* what, bool ok, const char* detail) { Check(what, ok, Utf8ToWide(detail)); }

std::wstring Num(float v) { return std::to_wstring(v); }
std::wstring Num(int v) { return std::to_wstring(v); }

// Las ocho piezas tocables del panel, por su ruta en la escena.
//
// El interactuable es un hijo VACIO de la malla, no la malla: asi salen las
// escenas del convertidor de Godot, y por eso `ResolveInteractable` existe.
// Escribir las rutas completas aqui es lo que hace que esta comprobacion siga
// diciendo algo cuando la sala gane piezas nuevas.
constexpr const char* kPanelPieces[] = {
    "MapAnomalyPlayerRoom/AnomalyBoton1Bolita/PhaseButton",
    "MapAnomalyPlayerRoom/AnomalyBoton2Bolita/PhaseButton",
    "MapAnomalyPlayerRoom/AnomalyBoton3Bolita/PhaseButton",
    "MapAnomalyPlayerRoom/PalancaModeloEnergiaHorizontal/LeverHandle",
    "MapAnomalyPlayerRoom/PalancaModeloEnergiaDiagonal/LeverHandle",
    "MapAnomalyPlayerRoom/PalancaModeloRefroVentilador/LeverHandle",
    "MapAnomalyPlayerRoom/PalancaModeloRefroVentilador2/LeverHandle",
    "MapAnomalyPlayerRoom/MapAnomalyPanelBase/PanelDesk",
};

// Un frame de simulacion a 60 Hz. Se usa el mismo numero en todas las
// comprobaciones para que "cuantos segundos tarda" sea comparable entre ellas.
constexpr float kStep = 1.0f / 60.0f;

void Advance(ControlPanel& panel, ReactorSim& sim, float seconds) {
    const int frames = static_cast<int>(seconds / kStep);
    for (int i = 0; i < frames; ++i) {
        panel.Tick(kStep);
        sim.Tick(kStep);
    }
}

// Un panel y su simulacion, atados como los ata GameRoot en el juego. Sin ese
// `Connect` la fase 1 no enciende los lasers, y media prueba de aqui estaria
// midiendo un reactor apagado - que es exactamente el error que se cometeria al
// escribir estas pruebas contra objetos sueltos.
struct Rig {
    ControlPanel panel;
    ReactorSim sim;

    Rig() : sim(&panel) {
        panel.phaseCompleted.Connect([this](int phase) { sim.OnPhaseCompleted(phase); });
    }

    Rig(const Rig&) = delete;
    Rig& operator=(const Rig&) = delete;
};

// Lleva un panel recien hecho hasta las tres fases completadas. Sin tapas
// conectadas, `CompletePhase` sigue de largo sola.
void UnlockLevers(ControlPanel& panel, ReactorSim& sim) {
    for (int phase = 1; phase <= tuning::kPhases; ++phase) {
        panel.PressPhase(phase);
        Advance(panel, sim, tuning::kPlaceholderPhaseSeconds + 0.2f);
    }
}

float Distance(const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

} // namespace

class R1Check : public IScript {
public:
    void OnStart() override {
        ProbarPanel();
        ProbarSimulacion();
    }

    void OnUpdate(float) override {
        ++m_frames;
        // Frame 5: la escena ya esta cargada y los scripts de las piezas ya
        // pasaron por su OnStart, asi que el registro esta completo.
        if (m_frames == 5) ProbarEscena();
        // A partir de ahi, una secuencia lenta: abrir las tres fases del panel
        // DE VERDAD (con sus tapas deslizandose) y mirar que la malla del mango
        // se mueva cuando el nivel cambia.
        if (m_frames >= 10) ProbarPalancaEnLaSalaDeVerdad();
    }

    void OnDestroy() override {
        Check(L"la secuencia de la sala llego hasta el final", m_pasoFinal >= 4,
              L"se quedo en el paso " + Num(m_pasoFinal) +
                  L" de 4. Las fases corren sus secuencias ENTERAS: la 1 dura unos 15 s y la 2 los "
                  L"83 s de su pista, asi que la corrida necesita ~135 SEGUNDOS de juego. Cuantos "
                  L"frames son eso depende de la maquina; R5Check dice cuanto duro esta");
    }

private:
    // --- Mitad 1: el dominio, sin motor ----------------------------------

    void ProbarPanel() {
        Rig rig;
        ControlPanel& panel = rig.panel;
        ReactorSim& sim = rig.sim;

        Check(L"un panel recien encendido no tiene ninguna fase hecha", panel.Phase() == 0,
              L"fase " + Num(panel.Phase()));
        Check(L"solo el primer boton esta listo",
              panel.StateOf(1) == ButtonState::Ready && panel.StateOf(2) == ButtonState::Locked &&
                  panel.StateOf(3) == ButtonState::Locked,
              L"1 esta ready, 2 y 3 locked");
        Check(L"las palancas empiezan tapadas", panel.LeversLocked(), L"LeversLocked() es true");
        Check(L"y todas en el nivel minimo",
              panel.Level(Lever::Lateral) == tuning::kLevelMin &&
                  panel.Level(Lever::Shield) == tuning::kLevelMin,
              L"nivel " + Num(panel.Level(Lever::Lateral)));

        // Tapadas quiere decir tapadas: mover una no hace nada. Esto importa
        // mas de lo que parece - es lo unico que impide que una partida
        // empiece con los lasers a fondo.
        int cambios = 0;
        panel.levelChanged.Connect([&cambios](Lever, int) { ++cambios; });
        panel.SetLevel(Lever::Lateral, 5);
        Check(L"con las palancas tapadas, mover una no hace nada",
              panel.Level(Lever::Lateral) == tuning::kLevelMin && cambios == 0,
              L"nivel " + Num(panel.Level(Lever::Lateral)) + L", " + Num(cambios) + L" senales");

        Check(L"un boton que no toca no acepta el clic", !panel.PressPhase(2),
              L"PressPhase(2) con la fase 1 sin hacer devolvio false");

        Check(L"el boton que toca si", panel.PressPhase(1), L"PressPhase(1) devolvio true");
        Check(L"y queda en marcha", panel.StateOf(1) == ButtonState::Running,
              ButtonStateName(panel.StateOf(1)));
        Check(L"apretarlo otra vez mientras corre no hace nada", !panel.PressPhase(1),
              L"el segundo PressPhase(1) devolvio false");

        // Sin nadie animando la tapa, la fase se completa sola al vencer el
        // placeholder y el boton siguiente queda listo.
        Advance(panel, sim, tuning::kPlaceholderPhaseSeconds + 0.2f);
        Check(L"la fase se completa sola al vencer el placeholder", panel.Phase() == 1,
              L"fase " + Num(panel.Phase()));
        Check(L"y destapa el boton siguiente", panel.StateOf(2) == ButtonState::Ready,
              ButtonStateName(panel.StateOf(2)));
        Check(L"la fase 1 encendio los lasers", sim.lasersOnline, L"lasersOnline es true");

        ProbarTapa();
        ProbarPalancasDesbloqueadas();
    }

    // La tapa: el dominio avisa y ESPERA. Es lo que en Godot era
    // `await cover.open()`, y lo que se rompe si alguien decide que el panel
    // puede seguir mientras el cristal todavia se desliza.
    void ProbarTapa() {
        Rig rig;
        ControlPanel& panel = rig.panel;
        ReactorSim& sim = rig.sim;
        int pedidas = 0;
        int ultima = 0;
        panel.coverOpening.Connect([&pedidas, &ultima](int phase) {
            ++pedidas;
            ultima = phase;
        });

        panel.PressPhase(1);
        Advance(panel, sim, tuning::kPlaceholderPhaseSeconds + 0.2f);
        Check(L"al completar una fase se pide abrir su tapa", pedidas == 1 && ultima == 1,
              Num(pedidas) + L" pedidos, ultimo para la fase " + Num(ultima));
        Check(L"y el panel espera a que se abra", panel.WaitingCover(),
              L"WaitingCover() es true");
        Check(L"mientras la tapa se desliza, el boton siguiente NO esta listo",
              panel.StateOf(2) == ButtonState::Locked, ButtonStateName(panel.StateOf(2)));

        // Diez segundos de espera: sin la contestacion de la vista, el panel no
        // avanza ni con todo el tiempo del mundo.
        Advance(panel, sim, 10.0f);
        Check(L"y no avanza solo por esperar", panel.StateOf(2) == ButtonState::Locked,
              L"despues de 10 s sigue " + std::wstring(Utf8ToWide(ButtonStateName(panel.StateOf(2)))));

        panel.CoverOpened(1);
        Check(L"cuando la vista contesta, el boton siguiente queda listo",
              panel.StateOf(2) == ButtonState::Ready && !panel.WaitingCover(),
              ButtonStateName(panel.StateOf(2)));

        // Una contestacion de una tapa que no se pidio se ignora: si no, un
        // CoverOpened perdido de la partida anterior adelantaria una fase.
        panel.CoverOpened(3);
        Check(L"una tapa que nadie pidio se ignora", panel.Phase() == 1,
              L"fase " + Num(panel.Phase()));
    }

    void ProbarPalancasDesbloqueadas() {
        Rig rig;
        ControlPanel& panel = rig.panel;
        ReactorSim& sim = rig.sim;
        int desbloqueos = 0;
        panel.leversUnlocked.Connect([&desbloqueos] { ++desbloqueos; });
        UnlockLevers(panel, sim);

        Check(L"las tres fases desbloquean las palancas",
              !panel.LeversLocked() && panel.Phase() == tuning::kPhases && desbloqueos == 1,
              L"fase " + Num(panel.Phase()) + L", " + Num(desbloqueos) + L" senal de desbloqueo");
        Check(L"y encienden los tres sistemas",
              sim.lasersOnline && sim.shieldOnline && sim.singularityOnline,
              L"lasers, escudo y singularidad");

        int cambios = 0;
        panel.levelChanged.Connect([&cambios](Lever, int) { ++cambios; });
        panel.SetLevel(Lever::Fans, 4);
        Check(L"ahora si se puede mover una palanca",
              panel.Level(Lever::Fans) == 4 && cambios == 1,
              L"nivel " + Num(panel.Level(Lever::Fans)) + L", " + Num(cambios) + L" senal");

        panel.SetLevel(Lever::Fans, 4);
        Check(L"ponerle el nivel que ya tiene no emite nada", cambios == 1,
              Num(cambios) + L" senales en total");

        panel.SetLevel(Lever::Fans, 99);
        Check(L"el nivel se recorta arriba", panel.Level(Lever::Fans) == tuning::kLevelMax,
              L"nivel " + Num(panel.Level(Lever::Fans)));
        panel.SetLevel(Lever::Fans, -3);
        Check(L"y abajo", panel.Level(Lever::Fans) == tuning::kLevelMin,
              L"nivel " + Num(panel.Level(Lever::Fans)));

        // Las cuatro son independientes. Un array mal indexado se ve
        // exactamente asi y de ninguna otra forma.
        panel.SetLevel(Lever::Lateral, 2);
        panel.SetLevel(Lever::Diagonal, 3);
        panel.SetLevel(Lever::Shield, 5);
        Check(L"las cuatro palancas son independientes",
              panel.Level(Lever::Lateral) == 2 && panel.Level(Lever::Diagonal) == 3 &&
                  panel.Level(Lever::Fans) == 1 && panel.Level(Lever::Shield) == 5,
              L"2 / 3 / 1 / 5");
    }

    // --- Mitad 1b: la simulacion -----------------------------------------

    void ProbarSimulacion() {
        // Apagada no pasa nada. Es la comprobacion que encuentra un sistema
        // que se enciende solo, que en una partida se ve como un reactor que
        // calienta sin que nadie haya tocado un boton.
        {
            Rig rig;
            ControlPanel& panel = rig.panel;
            ReactorSim& sim = rig.sim;
            Advance(panel, sim, 30.0f);
            Check(L"con todo apagado el nucleo se queda en el ambiente",
                  std::fabs(sim.temp - tuning::kAmbientTemp) < 0.5f,
                  Num(sim.temp) + L" K (ambiente: " + Num(tuning::kAmbientTemp) + L")");
            // CORE SUPERCOOLED y no STANDBY, y no es un error del port: el
            // umbral de frio del original es 120 K y el ambiente son 22, asi
            // que reactor_sim.gd tambien canta CORE SUPERCOOLED desde el primer
            // frame. Se deja igual a proposito - cambiarlo seria arreglar el
            // juego dentro de una migracion, que es como se pierde la
            // posibilidad de comparar las dos versiones. Queda anotado en
            // docs/02 como algo a decidir con el juego delante.
            Check(L"el estado de arranque es el del original (CORE SUPERCOOLED)",
                  sim.Status() == ReactorStatus::CoreSupercooled, ReactorStatusName(sim.Status()));
            Check(L"sin alarma", sim.Alarm() == 0, Num(sim.Alarm()));
        }

        // Los lasers a fondo, sin escudo: el nucleo se va muy arriba. El
        // numero exacto no se comprueba - depende del balance y cambiarlo es
        // legitimo - pero el umbral de lectura si, porque es el que hace que el
        // panel diga CORE OVERHEAT.
        {
            Rig rig;
            ControlPanel& panel = rig.panel;
            ReactorSim& sim = rig.sim;
            UnlockLevers(panel, sim);
            sim.shieldOnline = false; // solo lasers, para aislar el calor
            panel.SetLevel(Lever::Lateral, tuning::kLevelMax);
            panel.SetLevel(Lever::Diagonal, tuning::kLevelMax);
            panel.SetLevel(Lever::Fans, tuning::kLevelMin);
            Advance(panel, sim, 120.0f);
            Check(L"los lasers a fondo pasan el umbral de sobrecalentamiento",
                  sim.temp > tuning::kHotTemp, Num(sim.temp) + L" K > " + Num(tuning::kHotTemp));
            Check(L"la potencia lateral llego a su objetivo",
                  std::fabs(sim.latPower - sim.latGoal) < 1.0f,
                  Num(sim.latPower) + L" de " + Num(sim.latGoal));
        }

        // Y al reves: con el escudo encendido, los lasers al minimo y el
        // refrigerante a fondo, el criogenico gana y el nucleo se va al piso.
        // Esta es la competencia que leen los finales.
        {
            Rig rig;
            ControlPanel& panel = rig.panel;
            ReactorSim& sim = rig.sim;
            UnlockLevers(panel, sim);
            panel.SetLevel(Lever::Lateral, tuning::kLevelMin);
            panel.SetLevel(Lever::Diagonal, tuning::kLevelMin);
            panel.SetLevel(Lever::Shield, tuning::kLevelMax);
            panel.SetLevel(Lever::Fans, tuning::kLevelMax);
            Advance(panel, sim, 180.0f);
            Check(L"con el refrigerante a fondo el nucleo cae por debajo del ambiente",
                  sim.temp < tuning::kColdTemp, Num(sim.temp) + L" K < " + Num(tuning::kColdTemp));
            Check(L"pero nunca por debajo del piso criogenico", sim.temp >= tuning::kCryoFloor - 0.001f,
                  Num(sim.temp) + L" K, piso " + Num(tuning::kCryoFloor));
            Check(L"y el panel lo canta", sim.Status() == ReactorStatus::CoreSupercooled,
                  ReactorStatusName(sim.Status()));
        }

        // La purga: irreversible, y se lleva los ventiladores con ella.
        {
            Rig rig;
            ControlPanel& panel = rig.panel;
            ReactorSim& sim = rig.sim;
            UnlockLevers(panel, sim);
            panel.SetLevel(Lever::Fans, tuning::kLevelMax);
            Advance(panel, sim, 10.0f);
            const float rpmAntes = sim.fanRpm;
            sim.Purge(4.0f, true);
            // 40 s y no 12: el golpe lleva el OBJETIVO al piso en 4 s, pero la
            // temperatura lo sigue con tau = 4 s, asi que a los 12 todavia
            // quedaban 97 K de inercia. La primera version de esta prueba media
            // eso y lo llamaba un fallo del piso criogenico - que es como se
            // termina "arreglando" una constante que estaba bien.
            Advance(panel, sim, 40.0f);
            Check(L"la purga se lleva los ventiladores", rpmAntes > 1.0f && sim.fanRpm < 1.0f,
                  L"de " + Num(rpmAntes) + L" a " + Num(sim.fanRpm) + L" RPM");
            Check(L"y con el golpe aguantando, el nucleo se queda en el piso",
                  sim.temp < tuning::kCryoFloor + 1.0f, Num(sim.temp) + L" K");

            sim.Purge(30.0f, false);
            Check(L"purgar dos veces no hace nada", sim.purgeTime == 4.0f,
                  L"purgeTime sigue en " + Num(sim.purgeTime) + L" s");
        }

        // El estado de mas abajo gana: durante un derretimiento la temperatura
        // pasa de sobra el umbral de CORE OVERHEAT, y lo que tiene que decir el
        // panel es MELTDOWN.
        {
            Rig rig;
            ControlPanel& panel = rig.panel;
            ReactorSim& sim = rig.sim;
            UnlockLevers(panel, sim);
            sim.meltdown = 0.5f;
            Advance(panel, sim, 20.0f);
            Check(L"el derretimiento le gana al sobrecalentamiento",
                  sim.Status() == ReactorStatus::Meltdown && sim.temp > tuning::kHotTemp,
                  std::wstring(Utf8ToWide(ReactorStatusName(sim.Status()))) + L" a " + Num(sim.temp) +
                      L" K");
            Check(L"y la alarma es la critica", sim.Alarm() == 2, Num(sim.Alarm()));
            sim.stabilizing = 1.0f;
            Advance(panel, sim, 1.0f);
            Check(L"estabilizar le gana al derretimiento", sim.Status() == ReactorStatus::Stabilizing,
                  ReactorStatusName(sim.Status()));
        }

        // La senal de cambio de estado suena UNA vez por cambio.
        {
            Rig rig;
            ControlPanel& panel = rig.panel;
            ReactorSim& sim = rig.sim;
            std::vector<ReactorStatus> secuencia;
            sim.statusChanged.Connect(
                [&secuencia](ReactorStatus status) { secuencia.push_back(status); });

            Advance(panel, sim, 5.0f);
            Check(L"el primer estado suena una vez y despues se queda quieto",
                  secuencia.size() == 1 && secuencia[0] == ReactorStatus::CoreSupercooled,
                  Num(static_cast<int>(secuencia.size())) + L" senales en 5 s");

            panel.PressPhase(1);
            Advance(panel, sim, tuning::kPlaceholderPhaseSeconds + 30.0f);
            Check(L"encender los lasers suena exactamente una vez mas",
                  secuencia.size() == 2 && secuencia[1] == ReactorStatus::EmittersOnline,
                  Num(static_cast<int>(secuencia.size())) + L" senales, ultimo estado " +
                      std::wstring(Utf8ToWide(ReactorStatusName(sim.Status()))));

            Advance(panel, sim, 10.0f);
            Check(L"y no vuelve a sonar sin que cambie nada", secuencia.size() == 2,
                  Num(static_cast<int>(secuencia.size())) + L" senales");
        }

        // El historial de la grafica (lo dibuja R2, lo calcula esto).
        {
            Rig rig;
            ControlPanel& panel = rig.panel;
            ReactorSim& sim = rig.sim;
            Advance(panel, sim, 5.0f);
            const int esperadas = static_cast<int>(5.0f / tuning::kHistoryStep);
            const int hay = static_cast<int>(sim.History().size());
            Check(L"el historial toma una muestra cada paso",
                  hay >= esperadas - 1 && hay <= esperadas + 1,
                  Num(hay) + L" muestras en 5 s, esperaba ~" + Num(esperadas));
            Advance(panel, sim, 120.0f);
            Check(L"y no crece mas alla de su tope",
                  static_cast<int>(sim.History().size()) == tuning::kHistorySize,
                  Num(static_cast<int>(sim.History().size())) + L" muestras, tope " +
                      Num(tuning::kHistorySize));
        }
    }

    // --- Mitad 2: la sala de verdad --------------------------------------

    void ProbarEscena() {
        Check(L"el host instalo la escena", SceneService::HasScene(),
              SceneService::HasScene() ? L"si" : L"NO");
        if (!SceneService::HasScene()) return;

        // LAS OCHO PIEZAS POR SU NOMBRE, Y NO UN TOTAL.
        //
        // Antes esto decia `RegisteredCount() == 8`, y era una mala prueba por
        // la razon de siempre: medir el total mide TODA la sala, no el panel.
        // Fallo en cuanto R2 colgo la terminal del CRT, que tambien es tocable
        // - o sea que el juego crecio y la prueba de R1 se puso roja sin que
        // nada de R1 hubiera cambiado. Una prueba que se rompe porque el juego
        // avanzo no prueba nada, y ademas ensena a ignorarla.
        //
        // Lo que de verdad importa es que cada pieza del panel se haya
        // enganchado SOLA - el reemplazo del cableado que el editor de Godot
        // hacia - y eso se pregunta pieza por pieza.
        int enganchadas = 0;
        std::wstring sueltas;
        for (const char* path : kPanelPieces) {
            const GameObject* node = FindByPath(SceneService::Roots(), path);
            if (node && GameWorld::Find(node)) {
                ++enganchadas;
            } else {
                sueltas += (sueltas.empty() ? L"" : L", ") + Utf8ToWide(path);
            }
        }
        const int total = static_cast<int>(std::size(kPanelPieces));
        Check(L"las ocho piezas tocables del panel se registraron solas", enganchadas == total,
              Num(enganchadas) + L" de " + Num(total) +
                  (sueltas.empty() ? L"" : L"; sin enganchar: " + sueltas));

        Check(L"las vistas de camara estan instaladas", Views::Ready(),
              Views::Ready() ? Utf8ToWide(Views::Current()) : L"NO");
        Check(L"y se arranca en la sala", Views::AtHome(), Utf8ToWide(Views::Current()));

        m_mango = FindByPath(SceneService::MutableRoots(),
                             "MapAnomalyPlayerRoom/PalancaModeloEnergiaHorizontal");
        Check(L"el mango de la palanca lateral esta en la escena", m_mango != nullptr,
              m_mango ? Utf8ToWide(m_mango->name) : L"no se encontro");
        if (m_mango) m_mangoEnUno = ComputeWorldPosition(*m_mango);

        // Y al panel, que es donde R1 se juega. Tambien deja la captura
        // encuadrada en lo que esta rebanada entrega.
        Check(L"se puede ir a la vista del panel", Views::GoTo("Panel"),
              Utf8ToWide(Views::Current()));

        ProbarAnclajesDelHud();
        ProbarProyeccion();
    }

    // Los puntos de los que cuelga el HUD del panel salen de la geometria de
    // las placas. Si una placa se reimporta sin sus submallas "1" y "5", el HUD
    // no dibuja NADA y no hay ningun error en ninguna parte - de ahi que esto
    // se compruebe aqui y no se confie en mirarlo.
    void ProbarAnclajesDelHud() {
        const auto& roots = SceneService::Roots();
        int placas = 0;
        int conRiel = 0;
        int conSimbolo = 0;
        for (int i = 0; i < kLeverCount; ++i) {
            const layout::LeverNodes* nodes = layout::LeverById(static_cast<Lever>(i));
            if (!nodes) continue;
            const GameObject* plate =
                FindByPath(roots, std::string(layout::kRoomRoot) + "/" + nodes->plate);
            if (!plate) continue;
            ++placas;
            DirectX::XMFLOAT3 first{}, last{}, icon{};
            if (SubmeshCenterWorld(*plate, "1", first) && SubmeshCenterWorld(*plate, "5", last)) {
                ++conRiel;
                m_rielHud = Distance(first, last);
            }
            if (IconQuadCenterWorld(*plate, icon)) ++conSimbolo;
        }
        Check(L"las cuatro placas del panel estan en la escena", placas == kLeverCount,
              Num(placas) + L" de " + Num(kLeverCount));
        Check(L"y las cuatro traen su columna de niveles (submallas 1 y 5)", conRiel == kLeverCount,
              Num(conRiel) + L" de " + Num(kLeverCount) + L", recorrido " + Num(m_rielHud) + L" m");
        Check(L"y su quad de simbolo", conSimbolo == kLeverCount,
              Num(conSimbolo) + L" de " + Num(kLeverCount));
    }

    // Del pixel al mundo y de vuelta. Es la comprobacion que encuentra una Y
    // invertida o un medio pixel de corrimiento en la proyeccion, que en
    // pantalla se ve como un HUD que no termina de caer sobre su pieza y que
    // se confunde con un problema de arte.
    void ProbarProyeccion() {
        const GameObject* camera = FindActiveCamera(SceneService::Roots());
        if (!camera || !camera->camera) return;
        const float w = UiService::Width() > 0.0f ? UiService::Width() : 320.0f;
        const float h = UiService::Height() > 0.0f ? UiService::Height() : 180.0f;
        const DirectX::XMMATRIX viewProj =
            ComputeGameCameraView(*camera) *
            ComputeGameCameraProjection(*camera->camera, ProjectType::Project3D, w / h);

        // Tres pixeles, no uno: el centro no distingue una Y invertida.
        const float puntos[3][2] = {{w * 0.5f, h * 0.5f}, {w * 0.25f, h * 0.2f}, {w * 0.8f, h * 0.75f}};
        float peor = 0.0f;
        int fallos = 0;
        for (const auto& punto : puntos) {
            Ray ray;
            if (!ScreenPointToRay(punto[0], punto[1], w, h, viewProj, ray)) {
                ++fallos;
                continue;
            }
            const DirectX::XMFLOAT3 enElMundo{ray.origin.x + ray.direction.x, ray.origin.y + ray.direction.y,
                                              ray.origin.z + ray.direction.z};
            DirectX::XMFLOAT2 devuelto{};
            if (!WorldToScreen(viewProj, enElMundo, w, h, devuelto)) {
                ++fallos;
                continue;
            }
            const float dx = devuelto.x - punto[0];
            const float dy = devuelto.y - punto[1];
            peor = std::max(peor, std::sqrt(dx * dx + dy * dy));
        }
        Check(L"del pixel al mundo y de vuelta cae en el mismo pixel", fallos == 0 && peor < 0.01f,
              L"peor desvio " + Num(peor) + L" px en 3 puntos, " + Num(fallos) + L" fallos");
    }

    // Abrir las tres fases del panel de verdad -con sus tapas deslizandose- y
    // despues mirar que mover una palanca mueva su malla.
    //
    // Por pasos y no de una: cada tapa tarda casi un segundo, y el punto de
    // esta comprobacion es justamente que el panel NO avance hasta que la tapa
    // termine. Hacerlo de una seria comprobar otra cosa.
    void ProbarPalancaEnLaSalaDeVerdad() {
        ControlPanel& panel = GameWorld::Panel();

        if (m_pasoFinal == 0) {
            // Las tres fases, una tras otra, dejando que el panel mande.
            if (panel.Phase() < tuning::kPhases) {
                if (panel.StateOf(panel.Phase() + 1) == ButtonState::Ready) {
                    panel.PressPhase(panel.Phase() + 1);
                }
                return;
            }
            if (panel.LeversLocked()) return; // la tapa de las palancas todavia
            Check(L"las tres fases se abren de verdad en la sala, con sus tapas",
                  !panel.LeversLocked() && panel.Phase() == tuning::kPhases,
                  L"fase " + Num(panel.Phase()) + L" en el frame " + Num(m_frames));
            m_pasoFinal = 1;
            return;
        }

        if (m_pasoFinal == 1) {
            panel.SetLevel(Lever::Lateral, tuning::kLevelMax);
            m_esperaHasta = m_frames + 40; // el encaje dura 0.18 s; 40 frames sobran
            m_pasoFinal = 2;
            return;
        }

        if (m_pasoFinal == 2) {
            if (m_frames < m_esperaHasta) return;
            if (!m_mango) {
                m_pasoFinal = 4;
                return;
            }
            const DirectX::XMFLOAT3 ahora = ComputeWorldPosition(*m_mango);
            const float recorrido = Distance(ahora, m_mangoEnUno);
            // Cuatro muescas. El paso por defecto es 1.67 cm, asi que el
            // recorrido entero ronda los 7 cm; se comprueba un rango ancho a
            // proposito, porque el numero sale de la placa y mover la placa es
            // un cambio legitimo. Lo que NO puede pasar es que sea cero (la
            // palanca no se movio) ni medio metro (el riel se midio mal).
            Check(L"mover la palanca mueve la malla del mango",
                  recorrido > 0.01f && recorrido < 0.5f,
                  L"se movio " + Num(recorrido) + L" m del nivel 1 al 5");
            m_recorrido = recorrido;
            panel.SetLevel(Lever::Lateral, tuning::kLevelMin);
            m_esperaHasta = m_frames + 40;
            m_pasoFinal = 3;
            return;
        }

        if (m_pasoFinal == 3) {
            if (m_frames < m_esperaHasta) return;
            const DirectX::XMFLOAT3 ahora = ComputeWorldPosition(*m_mango);
            const float vuelta = Distance(ahora, m_mangoEnUno);
            Check(L"y volver al nivel 1 la devuelve a donde estaba",
                  vuelta < m_recorrido * 0.05f + 0.001f,
                  L"quedo a " + Num(vuelta) + L" m del punto de partida");

            // Se deja el panel en algo que se vea: los lasers a media potencia
            // y el refrigerante alto, para que la captura muestre numeros vivos
            // y no un reactor apagado.
            panel.SetLevel(Lever::Lateral, 3);
            panel.SetLevel(Lever::Diagonal, 2);
            panel.SetLevel(Lever::Fans, 4);
            panel.SetLevel(Lever::Shield, 3);
            m_pasoFinal = 4;
        }
    }

    int m_frames = 0;
    int m_pasoFinal = 0;
    int m_esperaHasta = 0;
    float m_recorrido = 0.0f;
    float m_rielHud = 0.0f;
    GameObject* m_mango = nullptr;
    DirectX::XMFLOAT3 m_mangoEnUno{0.0f, 0.0f, 0.0f};
};

AN0NALY_REGISTER_CHECK(R1Check)

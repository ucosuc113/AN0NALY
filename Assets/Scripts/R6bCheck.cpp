// R6-b (el tablero de reles del refrigerante y la sala de emergencia),
// comprobado.
//
// LA MITAD QUE IMPORTA NO NECESITA ESCENA, Y ES LA QUE UNA PARTIDA NO PRUEBA.
//
// Lo que el tablero promete es que el quemado NUNCA deja el circuito sin salida
// - salvo que se le pida, en el acto III. Jugandolo saldria una secuencia de
// quemado por derretimiento, o sea una cada tres minutos; con `Core/CoolantGrid`
// sin motor son dos mil secuencias en un frame, cada una sembrada distinto, y
// se mira el invariante despues de CADA canal quemado.
//
// La otra pregunta de dominio es la costura con el reactor: que un camino
// cortado deje al escudo sin caudal, y que un tablero FUERA de juego no corte
// nada aunque haya quedado cortado. Tambien con un `for`, sobre un `ReactorSim`
// propio y no el de la partida.
//
// LA SALA DE EMERGENCIA, IGUAL: casi todo sin escena. Sus dos botones con
// consecuencias son FINALES del juego decididos por temperatura en el instante
// de apretar, y la secuencia (llaves, seguro, apagado) tiene un orden que se
// rompe en silencio si nadie lo mira. Con `Core/EmergencyConsole` son dos lineas
// por caso, a cualquier temperatura.
//
// Y la costura que R6-a dejo anotada sin cubrir - el director leyendo el reactor
// de verdad - se prueba aqui con la purga, que es un momento exacto: reactor,
// vigilancia y consola juntos en un `for`, apretando el boton a 10.000 K y
// mirando que el congelamiento llegue solo y EN SILENCIO.
//
// Lo que NO se hace es apretar el boton en la partida de la suite: la purga es
// irreversible (los ventiladores no vuelven nunca) y terminaria la partida en
// congelamiento, o sea se llevaria por delante las fases 2 y 3 de todas las
// demas pruebas. En la sala se mira lo que la sala tiene que tener puesto: las
// once piezas tocables, las seis vistas con su padre, las tres pantallas en su
// cristal, y que la consola arranque cerrada.
//
// LA MITAD CON FRAME mira las dos costuras que solo existen en la sala: que el
// reactor de la partida lea el tablero de `GameWorld` (y no uno propio), y que
// el monitor derecho cambie de trabajo cuando el tablero entra en juego y lo
// devuelva al salir.
//
// Se hace en una ventana elegida, y la eleccion es la mitad de la prueba: con el
// monitor ya encendido (si no, no hay tablero que mostrar) y ANTES de que el
// escudo exista. Sin escudo el reactor no manda refrigerante a ningun lado
// (`coolantGoal` es cero), asi que cortar la ruta ahi mueve `route` - que es lo
// que se mide - y no mueve nada que otra prueba este mirando. Despues del
// escudo, el mismo corte cocinaria el escudo de todos.

#include "Core/ControlPanel.h"
#include "Core/CoolantGrid.h"
#include "Core/CrisisWatch.h"
#include "Core/EmergencyConsole.h"
#include "Core/ReactorSim.h"
#include "Data/CrisisTuning.h"
#include "Data/EmergencyLayout.h"
#include "Services/GameWorld.h"
#include "Services/MeshPoints.h"
#include "Services/Monitors.h"
#include "Services/Views.h"
#include "View/MonitorScreen.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Rendering/MeshCache.h"
#include "Engine/Rendering/SceneRenderer.h" // SubmeshMaterialPath
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"
#include "Engine/Text.h"
#include "Engine/UI/Screens.h"

#include <DirectXMath.h>

#include <algorithm>
#include <cmath>
#include <string>

using namespace strace;
using namespace anomaly;

namespace {

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[r6b] OK   " : L"[r6b] FALLA ") + what + L"  -  " + detail);
}

std::wstring Num(float v) { return std::to_wstring(v); }
std::wstring Num(int v) { return std::to_wstring(v); }

constexpr float kStep = 1.0f / 60.0f;
constexpr const char* kRightMonitor = "MapAnomalyPlayerRoom/MonitorDer";

// --- El tablero, sin escena ----------------------------------------------

void GridChecks() {
    // 1. Recien hecho: entero, fuera de juego, con camino.
    {
        CoolantGrid g;
        bool middle = true;
        for (int c = 0; c < CoolantGrid::kCols; ++c) middle = middle && g.Selected(c) == 1;
        Check(L"un tablero nuevo esta entero y con camino",
              !g.Active() && g.Flow() && g.BurnedCount() == 0 && middle && g.Solvable(),
              L"activo=" + Num(g.Active() ? 1 : 0) + L", caudal=" + Num(g.Flow() ? 1 : 0) +
                  L", quemados=" + Num(g.BurnedCount()));
    }

    // 2. Lo que Select rechaza.
    {
        CoolantGrid g;
        const bool same = g.Select(0, 1);
        const bool out = g.Select(5, 0) || g.Select(0, 3) || g.Select(-1, 0);
        Check(L"elegir el canal que ya estaba, o uno fuera del tablero, no hace nada", !same && !out,
              L"mismo=" + Num(same ? 1 : 0) + L", fuera=" + Num(out ? 1 : 0));
    }

    // 3. La regla del caudal: vecinos a una fila pasan, a dos no. Y el evento
    //    sale UNA vez por cambio, no una por clic.
    {
        CoolantGrid g;
        int cambios = 0;
        bool ultimo = true;
        g.flowChanged.Connect([&](bool ok) {
            ++cambios;
            ultimo = ok;
        });
        g.Select(2, 0);
        const bool unaFila = g.Flow();
        g.Select(3, 2);
        const bool dosFilas = g.Flow();
        g.Select(4, 2);
        Check(L"el caudal pasa entre canales a una fila y se corta a dos", unaFila && !dosFilas,
              L"(1,1)->(2,0): " + Num(unaFila ? 1 : 0) + L", (2,0)->(3,2): " + Num(dosFilas ? 1 : 0));
        Check(L"el corte se avisa una vez, no una por clic", cambios == 1 && !ultimo,
              Num(cambios) + L" avisos, el ultimo " + (ultimo ? L"con caudal" : L"sin caudal"));
    }

    // 4. Un canal quemado no se puede elegir.
    {
        CoolantGrid g;
        g.Seed(7);
        const CoolantGrid::Cell c = g.BurnOne();
        const int other = c.row == 0 ? 2 : 0;
        // Primero a otro canal del mismo banco, para que el quemado no sea "el
        // que ya estaba" (eso tambien devolveria false y no probaria nada).
        g.Select(c.col, other);
        const bool picked = g.Select(c.col, c.row);
        Check(L"un canal quemado no se puede elegir", c.Valid() && !picked && g.IsBurned(c.col, c.row),
              L"quemado (" + Num(c.col) + L"," + Num(c.row) + L"), elegirlo devolvio " +
                  Num(picked ? 1 : 0));
    }

    // 5. EL INVARIANTE. Dos mil secuencias, cada una quemando hasta que ya no
    //    se puede sin dejar el circuito sin salida, y mirando despues de CADA
    //    canal. Que en ninguna quede sin solucion es lo que el tablero promete.
    {
        int rotas = 0, minimo = 99, maximo = 0;
        for (unsigned int seed = 1; seed <= 2000; ++seed) {
            CoolantGrid g;
            g.Seed(seed * 2654435761u);
            while (g.BurnOne().Valid()) {
                if (!g.Solvable()) ++rotas;
            }
            const int n = g.BurnedCount();
            minimo = n < minimo ? n : minimo;
            maximo = n > maximo ? n : maximo;
        }
        Check(L"el quemado normal nunca deja el circuito sin salida (2000 secuencias)", rotas == 0,
              Num(rotas) + L" pasos sin salida; se quemaron entre " + Num(minimo) + L" y " +
                  Num(maximo) + L" canales antes de no poder seguir");
        // Y se detiene antes de quemarlo todo: con 5x3 y la regla de vecinos,
        // un camino necesita al menos cinco canales sanos.
        Check(L"y se detiene dejando un camino entero en pie", maximo <= 10 && minimo >= 1,
              L"maximo " + Num(maximo) + L" de 15");
    }

    // 6. Con `force` quema aunque no quede salida, hasta el ultimo.
    {
        CoolantGrid g;
        g.Seed(99);
        int n = 0;
        while (g.BurnOne(true).Valid()) ++n;
        Check(L"el quemado forzado del acto III quema hasta el ultimo canal",
              n == 15 && g.BurnedCount() == 15 && !g.Flow() && !g.Solvable(),
              Num(n) + L" quemados, caudal=" + Num(g.Flow() ? 1 : 0));
    }

    // 7. Quemar el canal elegido mueve la eleccion al primero sano del banco:
    //    un rele quemado no puede quedar cerrado en la pantalla.
    {
        bool movido = true;
        int probados = 0;
        for (unsigned int seed = 1; seed <= 400; ++seed) {
            CoolantGrid g;
            g.Seed(seed);
            const int antes[CoolantGrid::kCols] = {g.Selected(0), g.Selected(1), g.Selected(2),
                                                   g.Selected(3), g.Selected(4)};
            const CoolantGrid::Cell c = g.BurnOne();
            if (!c.Valid() || antes[c.col] != c.row) continue;
            ++probados;
            int primero = -1;
            for (int r = 0; r < CoolantGrid::kRows && primero < 0; ++r) {
                if (!g.IsBurned(c.col, r)) primero = r;
            }
            movido = movido && g.Selected(c.col) == primero && !g.IsBurned(c.col, g.Selected(c.col));
        }
        Check(L"quemar el canal elegido salta al primero sano del banco", movido && probados > 0,
              Num(probados) + L" casos en que se quemo justo el elegido");
    }

    // 8. Reproducible: la misma semilla da el mismo tablero. Sin esto, la prueba
    //    5 no se podria repetir para mirar un fallo.
    {
        CoolantGrid a, b;
        a.Seed(4242);
        b.Seed(4242);
        bool same = true;
        for (int i = 0; i < 8; ++i) {
            const CoolantGrid::Cell ca = a.BurnOne(), cb = b.BurnOne();
            same = same && ca.col == cb.col && ca.row == cb.row;
        }
        Check(L"la misma semilla quema los mismos canales", same, L"8 quemados comparados");
    }

    // 9. Start empieza de cero, Stop no borra.
    {
        CoolantGrid g;
        g.Seed(3);
        g.BurnOne();
        g.Start();
        const int alEmpezar = g.BurnedCount();
        const bool activo = g.Active();
        g.BurnOne();
        g.Stop();
        Check(L"poner el tablero en juego lo deja entero; sacarlo no borra lo quemado",
              activo && alEmpezar == 0 && !g.Active() && g.BurnedCount() == 1,
              L"al empezar " + Num(alEmpezar) + L" quemados, al parar " + Num(g.BurnedCount()));
    }
}

// --- La costura con el reactor, sin escena -----------------------------------

// Un reactor con el escudo encendido y el refrigerante del escudo al maximo,
// avanzado `seconds` con o sin tablero.
struct Reading {
    float route = 0.0f;
    float coolant = 0.0f;
    float integrity = 0.0f;
};

Reading RunReactor(const CoolantGrid* grid, float seconds) {
    ControlPanel panel;
    ReactorSim sim(&panel);
    sim.SetRouting(grid);
    sim.OnPhaseCompleted(1);
    sim.OnPhaseCompleted(2);
    for (float t = 0.0f; t < seconds; t += kStep) sim.Tick(kStep);
    return Reading{sim.route, sim.coolant, sim.shieldIntegrity};
}

void ReactorChecks() {
    const Reading libre = RunReactor(nullptr, 12.0f);

    CoolantGrid cortado;
    cortado.Start();
    cortado.Select(2, 0);
    cortado.Select(3, 2);
    const Reading sinCaudal = RunReactor(&cortado, 12.0f);
    Check(L"con el camino cortado no llega refrigerante al escudo",
          sinCaudal.route < 0.01f && sinCaudal.coolant < 0.5f && libre.coolant > 5.0f,
          L"ruta " + Num(sinCaudal.route) + L", caudal " + Num(sinCaudal.coolant) + L" (entero: " +
              Num(libre.coolant) + L")");
    Check(L"y el escudo se cocina mas rapido que con caudal",
          sinCaudal.integrity < libre.integrity - 5.0f,
          Num(sinCaudal.integrity) + L"% contra " + Num(libre.integrity) + L"%");

    // Fuera de juego no corta, aunque haya quedado cortado: el derretimiento se
    // estabiliza con el tablero hecho un desastre y el escudo tiene que volver a
    // recibir caudal igual.
    cortado.Stop();
    const Reading fuera = RunReactor(&cortado, 12.0f);
    Check(L"un tablero fuera de juego no corta nada aunque haya quedado cortado",
          fuera.route > 0.99f && std::fabs(fuera.coolant - libre.coolant) < 0.01f,
          L"ruta " + Num(fuera.route) + L", caudal " + Num(fuera.coolant));
}

// --- La consola de emergencia, sin escena --------------------------------

EmergencyInputs Calm() {
    EmergencyInputs in;
    in.temp = 3000.0f;
    in.emergencyAvailable = false;
    return in;
}

EmergencyInputs Disaster(float temp) {
    EmergencyInputs in;
    in.temp = temp;
    in.emergencyAvailable = true;
    return in;
}

const wchar_t* LampName(Lamp lamp) {
    switch (lamp) {
        case Lamp::Blocked: return L"rojo";
        case Lamp::Ready: return L"azul";
        case Lamp::Active: return L"verde";
    }
    return L"?";
}

void ConsoleChecks() {
    using namespace anomaly::crisis;

    // 1. Sin desastre la sala no se abre, y la consola entera esta en rojo.
    {
        EmergencyConsole c;
        const bool opened = c.Open(Calm());
        Check(L"sin desastre la sala no se abre", !opened && !c.IsOpen() && c.KeyLamp() == Lamp::Blocked,
              L"abrio=" + Num(opened ? 1 : 0) + L", llaves en " + LampName(c.KeyLamp()));
    }

    // 2. La secuencia, en orden y con sus luces.
    {
        EmergencyConsole c;
        const EmergencyInputs in = Disaster(12000.0f);
        c.Open(in);
        const Lamp keysAfterOpen = c.KeyLamp();
        const bool flipBeforeKeys = c.Flip(0, in);
        c.InsertKeys();
        const Lamp s0 = c.SwitchLamp(0), s1 = c.SwitchLamp(1);
        const bool rightFirst = c.Flip(1, in);
        Check(L"con la sala abierta las llaves se piden en azul, y sin llaves no gira nada",
              keysAfterOpen == Lamp::Ready && !flipBeforeKeys,
              std::wstring(L"llaves en ") + LampName(keysAfterOpen) + L", girar sin llaves=" +
                  Num(flipBeforeKeys ? 1 : 0));
        Check(L"el apagado no gira antes que el seguro",
              !rightFirst && s0 == Lamp::Ready && s1 == Lamp::Blocked && c.Shutdown() == ShutdownResult::None,
              std::wstring(L"seguro en ") + LampName(s0) + L", apagado en " + LampName(s1) +
                  L", girarlo primero=" + Num(rightFirst ? 1 : 0));
        c.Flip(0, in);
        const Lamp s0b = c.SwitchLamp(0), s1b = c.SwitchLamp(1);
        c.Flip(1, in);
        Check(L"con el seguro puesto el apagado pasa a azul, y girarlo lo arma",
              s0b == Lamp::Active && s1b == Lamp::Ready && c.SwitchLamp(1) == Lamp::Active &&
                  c.Shutdown() != ShutdownResult::None,
              std::wstring(L"seguro en ") + LampName(s0b) + L", apagado en " + LampName(s1b) + L" -> " +
                  LampName(c.SwitchLamp(1)));
    }

    // 3. El apagado se decide por temperatura, a un lado y al otro del umbral.
    {
        auto shutdownAt = [](float temp) {
            EmergencyConsole c;
            const EmergencyInputs in = Disaster(temp);
            c.Open(in);
            c.InsertKeys();
            c.Flip(0, in);
            c.Flip(1, in);
            return c.Shutdown();
        };
        const ShutdownResult early = shutdownAt(kShutdownMaxTemp - 100.0f);
        const ShutdownResult late = shutdownAt(kShutdownMaxTemp + 100.0f);
        Check(L"el apagado a tiempo desarma; tarde, detona",
              early == ShutdownResult::Disarm && late == ShutdownResult::Detonation,
              Num(static_cast<int>(kShutdownMaxTemp)) + L" K de umbral");
    }

    // 4. La purga: escotilla primero, umbral de desbloqueo, y la suerte por
    //    temperatura.
    {
        auto purgeAt = [](float temp, bool lift) {
            EmergencyConsole c;
            const EmergencyInputs in = Disaster(temp);
            c.Open(in);
            if (lift) c.LiftCover();
            return c.Purge(in);
        };
        Check(L"el boton criogenico no se aprieta con la escotilla bajada",
              purgeAt(10000.0f, false) == PurgeResult::None, L"10000 K, escotilla cerrada");
        Check(L"ni por debajo del umbral de desbloqueo",
              purgeAt(kPurgeUnlockTemp - 1.0f, true) == PurgeResult::None,
              Num(static_cast<int>(kPurgeUnlockTemp)) + L" K de umbral");
        Check(L"por debajo del limite la purga alcanza; por encima, no",
              purgeAt(kPurgeSafeTemp - 100.0f, true) == PurgeResult::Holds &&
                  purgeAt(kPurgeSafeTemp + 100.0f, true) == PurgeResult::Fails,
              Num(static_cast<int>(kPurgeSafeTemp)) + L" K de limite");

        EmergencyConsole c;
        EmergencyInputs in = Disaster(10000.0f);
        c.Open(in);
        c.LiftCover();
        c.Purge(in);
        const PurgeResult again = c.Purge(in);
        EmergencyConsole other;
        in.reactorPurged = true;
        other.Open(in);
        other.LiftCover();
        Check(L"las reservas se vacian una sola vez",
              again == PurgeResult::None && other.Purge(in) == PurgeResult::None,
              L"una segunda purga, y una consola nueva con el reactor ya purgado");
    }

    // 5. Cuando hay "desastre": la vigilancia de R6-a lo sabe.
    {
        CrisisWatch w;
        const bool calm = w.EmergencyAvailable(3000.0f);
        const bool warm = w.EmergencyAvailable(crisis::kWarnTemp + 1.0f);
        // La contencion cediendo por el escudo roto, con el nucleo templado:
        // tambien es desastre, aunque el termometro no lo diga.
        CrisisInputs broken;
        broken.temp = 3000.0f;
        broken.shieldOnline = true;
        broken.shieldIntegrity = 10.0f;
        w.Tick(1.0f, broken);
        const bool breach = w.EmergencyAvailable(3000.0f);
        Check(L"la sala se abre con el aviso termico o con la contencion cediendo, no antes",
              !calm && warm && breach,
              L"tranquilo=" + Num(calm ? 1 : 0) + L", aviso=" + Num(warm ? 1 : 0) + L", escudo roto=" +
                  Num(breach ? 1 : 0));
    }
}

// La costura entera de la purga, con un `for`: el reactor caliente, la
// vigilancia mirandolo y la consola decidiendo. Lo que tiene que pasar es que el
// congelamiento llegue SOLO - nadie lo dispara, lo dispara la temperatura que la
// purga hundio - y que su cuenta no ponga un solo cartel.
void PurgeSeamChecks() {
    using namespace anomaly::crisis;
    ControlPanel panel;
    ReactorSim sim(&panel);
    sim.OnPhaseCompleted(1);
    sim.OnPhaseCompleted(2);
    // Un nucleo pasado de vueltas, puesto a mano: llegar ahi con palancas tarda
    // un minuto y no es lo que se prueba.
    sim.temp = 10000.0f;

    CrisisWatch watch;
    EmergencyConsole console;
    EmergencyInputs in;
    in.temp = sim.temp;
    in.emergencyAvailable = watch.EmergencyAvailable(sim.temp);
    console.Open(in);
    console.LiftCover();
    const PurgeResult result = console.Purge(in);
    sim.Purge(kPurgeSeconds, result == PurgeResult::Holds);

    float t = 0.0f;
    float tFreeze = -1.0f;
    bool cryoSpoke = false;
    while (t < 120.0f) {
        sim.Tick(kStep);
        CrisisInputs ci;
        ci.temp = sim.temp;
        ci.shieldOnline = sim.shieldOnline;
        ci.shieldIntegrity = sim.shieldIntegrity;
        ci.purged = sim.purged;
        ci.quenchHolds = sim.quenchHolds;
        const CrisisOutcome got = watch.Tick(kStep, ci);
        t += kStep;
        const CrisisStep step = watch.Report().step;
        if ((step == CrisisStep::CryoLock || step == CrisisStep::Supercooled) && !watch.Report().title.empty()) {
            cryoSpoke = true;
        }
        if (got == CrisisOutcome::Freeze) {
            tFreeze = t;
            break;
        }
        if (got != CrisisOutcome::None) break;
    }
    Check(L"una purga a 10000 K alcanza, y el congelamiento llega solo", result == PurgeResult::Holds &&
                                                                         tFreeze > 0.0f,
          tFreeze > 0.0f ? L"a los " + Num(tFreeze) + L" s, nucleo a " + Num(sim.temp) + L" K"
                         : L"NO llego en 120 s; nucleo a " + Num(sim.temp) + L" K");
    Check(L"y la cuenta del congelamiento no pone un solo cartel", !cryoSpoke,
          cryoSpoke ? L"aparecio CRYO LOCK o CORE SUPERCOOLED" : L"en silencio, como pide el diseno");
    Check(L"y los ventiladores no vuelven nunca", sim.fanGoal == 0.0f && sim.coolant < 0.01f,
          L"objetivo " + Num(sim.fanGoal) + L" RPM, caudal " + Num(sim.coolant));
}

// --- La sala, en la escena -----------------------------------------------

std::string RoomPath(const char* child) { return std::string("MapAnomalyPlayerRoom/EmergencyRoom/") + child; }

bool IsIdentityMap(const ScreenBinding& b) {
    return std::fabs(b.uvMatrix.x - 1.0f) < 1e-6f && std::fabs(b.uvMatrix.y) < 1e-6f &&
           std::fabs(b.uvMatrix.z) < 1e-6f && std::fabs(b.uvMatrix.w - 1.0f) < 1e-6f &&
           std::fabs(b.uvOffset.x) < 1e-6f && std::fabs(b.uvOffset.y) < 1e-6f;
}

// CUANTO SE EQUIVOCA EL MAPA DE LA UV, en texeles de la pantalla.
//
// "El mapa no es la identidad" era la pregunta que hacia R2Check, y no alcanza:
// un mapa medido de un triangulo malo tampoco es la identidad, y deja la
// pantalla cizallada y doblada sobre si misma. Lo que hay que preguntar es si
// el mapa ACIERTA: para cada vertice del cristal, donde dice el mapa que cae su
// UV, y donde cae de verdad sobre la superficie. La diferencia, en texeles, es
// cuanto se corre el contenido en ese rincon.
//
// La posicion "de verdad" se calcula con la misma convencion que el motor usa
// para medir (normal por el orden de los vertices del primer triangulo, arriba
// por el Y del mundo, `normal x up` a la derecha): si se calculara con otra, la
// prueba mediria la diferencia entre dos convenciones y no el error.
float UvMapErrorTexels(const GameObject& node, int glass, const ScreenBinding& b, int width, int height) {
    MeshCache* meshes = SceneService::Meshes();
    if (!meshes || glass < 0) return 1e9f;
    const MeshCache::Resolved resolved = meshes->Resolve(SceneService::ProjectRoot(), node.meshPath);
    if (!resolved.Valid()) return 1e9f;
    const MeshData& mesh = *resolved.mesh;
    const SubMesh& sub = mesh.submeshes[static_cast<size_t>(glass)];

    using namespace DirectX;
    const XMMATRIX world = ComputeWorldMatrix(node);
    auto at = [&](uint32_t i) {
        return XMVector3Transform(XMLoadFloat3(&mesh.vertices[mesh.indices[sub.firstIndex + i]].position), world);
    };
    const XMVECTOR n = XMVector3Normalize(XMVector3Cross(XMVectorSubtract(at(1), at(0)), XMVectorSubtract(at(2), at(0))));
    const XMVECTOR worldUp = XMVectorSet(0, 1, 0, 0);
    const XMVECTOR up = XMVector3Normalize(XMVectorSubtract(worldUp, XMVectorScale(n, XMVectorGetX(XMVector3Dot(worldUp, n)))));
    const XMVECTOR right = XMVector3Cross(n, up);

    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    for (uint32_t i = 0; i < sub.indexCount; ++i) {
        const float x = XMVectorGetX(XMVector3Dot(at(i), right));
        const float y = XMVectorGetX(XMVector3Dot(at(i), up));
        minX = std::min(minX, x);
        maxX = std::max(maxX, x);
        minY = std::min(minY, y);
        maxY = std::max(maxY, y);
    }
    float worst = 0.0f;
    for (uint32_t i = 0; i < sub.indexCount; ++i) {
        const XMFLOAT2& uv = mesh.vertices[mesh.indices[sub.firstIndex + i]].uv;
        const float sTrue = (XMVectorGetX(XMVector3Dot(at(i), right)) - minX) / (maxX - minX);
        const float tTrue = (maxY - XMVectorGetX(XMVector3Dot(at(i), up))) / (maxY - minY);
        const float sMap = b.uvMatrix.x * uv.x + b.uvMatrix.y * uv.y + b.uvOffset.x;
        const float tMap = b.uvMatrix.z * uv.x + b.uvMatrix.w * uv.y + b.uvOffset.y;
        worst = std::max(worst, std::max(std::fabs(sMap - sTrue) * width, std::fabs(tMap - tTrue) * height));
    }
    return worst;
}

void RoomChecks() {
    using namespace anomaly::emergency;
    const auto& roots = SceneService::Roots();

    // Las once piezas tocables, por nombre. Un renombre en la escena se ve aqui
    // y no como un boton que no responde.
    const char* touchable[] = {"BotonAbrirEmergency/OpenDoorButton", "BotonCriogenico/PurgeButton",
                               "CristalDesplegableBotonCriogenico/CoverLatch", "LlaveModelo/KeySlot",
                               "PalancaIzq/SwitchSafety", "PalancaDer/SwitchShutdown",
                               "PuertaEmergency/DoorFocus", "TableEmergency/ConsoleFocus",
                               "MonitorDer/MonitorFocus", "MonitorIzq/MonitorFocus", "MonitorUp/MonitorFocus"};
    std::wstring missing;
    int found = 0;
    for (const char* rel : touchable) {
        const GameObject* node = FindByPath(roots, RoomPath(rel));
        if (node && GameWorld::Find(node)) {
            ++found;
        } else {
            missing += (missing.empty() ? L"" : L", ") + Utf8ToWide(rel);
        }
    }
    Check(L"las once piezas tocables de la sala estan registradas", missing.empty(),
          missing.empty() ? Num(found) + L" de 11" : L"faltan: " + missing);

    // Las vistas, y a donde vuelve BACK desde cada una.
    struct ViewParent {
        const char* view;
        const char* parent;
    };
    const ViewParent views[] = {{kViewRoom, "Room"},        {kViewButton, "Room"},
                                {kViewPanel, kViewRoom},    {kViewCooling, kViewRoom},
                                {kViewCore, kViewRoom},     {kViewEnvelope, kViewRoom}};
    std::wstring wrong;
    for (const ViewParent& v : views) {
        if (!Views::Has(v.view)) {
            wrong += (wrong.empty() ? L"" : L", ") + Utf8ToWide(v.view) + L" no existe";
        } else if (Views::ParentOf(v.view) != v.parent) {
            wrong += (wrong.empty() ? L"" : L", ") + Utf8ToWide(v.view) + L" vuelve a " +
                     Utf8ToWide(Views::ParentOf(v.view));
        }
    }
    Check(L"las seis vistas de la sala existen, y BACK vuelve a la sala y no a la otra punta",
          wrong.empty(), wrong.empty() ? L"6 de 6" : wrong);

    // Las tres pantallas: en el cristal (Material.028), con el mapa medido, con
    // material en el cristal y en NADA mas - la misma pregunta que R2Check le
    // hace a los monitores de la sala, y por la misma razon.
    int ok = 0;
    std::wstring bad;
    for (const char* name : {kMonitorRight, kMonitorLeft, kMonitorUp}) {
        GameObject* node = FindByPath(SceneService::MutableRoots(), RoomPath(name));
        if (!node) {
            bad += Utf8ToWide(name) + L" no esta; ";
            continue;
        }
        const ScreenBinding b = Screens::Bindings().For(*node);
        const int glass = SubmeshNamed(*node, kScreenMaterial);
        bool glassMat = false, otherMat = false;
        MeshCache* meshes = SceneService::Meshes();
        if (meshes) {
            const MeshCache::Resolved mesh = meshes->Resolve(SceneService::ProjectRoot(), node->meshPath);
            int i = -1;
            if (mesh.Valid()) {
                for (const SubMesh& sub : mesh.mesh->submeshes) {
                    ++i;
                    const bool has = !SubmeshMaterialPath(*node, sub).empty();
                    if (i == glass) glassMat = has;
                    else if (has) otherMat = true;
                }
            }
        }
        const bool good = b.texture != TextureHandle::None && glass >= 0 && b.submesh == glass &&
                          !IsIdentityMap(b) && glassMat && !otherMat;
        if (good) {
            ++ok;
        } else {
            bad += Utf8ToWide(name) + L": atada=" + Num(b.texture != TextureHandle::None ? 1 : 0) +
                   L" submalla " + Num(b.submesh) + L"/" + Num(glass) + L" mapa=" +
                   Num(IsIdentityMap(b) ? 0 : 1) + L" material=" + Num(glassMat ? 1 : 0) + L" carcasa=" +
                   Num(otherMat ? 1 : 0) + L"; ";
        }
    }
    Check(L"las tres pantallas de la sala estan en su cristal, medidas y con material solo ahi", ok == 3,
          ok == 3 ? L"3 de 3" : bad);

    // Y que el mapa ACIERTE. El umbral no es cero porque no puede serlo: estos
    // cristales son rectangulos de esquinas redondeadas y su UV se aparta de un
    // plano en las esquinas, asi que ni el mejor mapa posible las clava (se
    // midio: 1,6 texeles en los dos de 200 y 2,9 en el de arriba, por minimos
    // cuadrados sobre los vertices). Cuatro texeles es eso con margen, y muy
    // lejos de un mapa malo, que se va a decenas.
    constexpr float kMaxMapErrorTexels = 4.0f;
    std::wstring errors;
    int precise = 0;
    for (const char* name : {kMonitorRight, kMonitorLeft, kMonitorUp}) {
        const GameObject* node = FindByPath(roots, RoomPath(name));
        if (!node) continue;
        const ScreenBinding b = Screens::Bindings().For(*node);
        const int w = name == std::string(kMonitorUp) ? kScreenWidthUp : kScreenWidth;
        SurfacePlane plane;
        const int glass = SubmeshNamed(*node, kScreenMaterial);
        const int h = SubmeshPlaneWorld(*node, glass, plane)
                          ? std::max(static_cast<int>(std::lround(w * plane.height / plane.width)), 8)
                          : 100;
        const float err = UvMapErrorTexels(*node, glass, b, w, h);
        if (err <= kMaxMapErrorTexels) ++precise;
        errors += Utf8ToWide(name) + L" " + Num(err) + L" tx; ";
    }
    Check(L"y el mapa de la UV acierta: el contenido no se corre mas de 4 texeles en ningun rincon",
          precise == 3, errors);

    // Y la consola arranca cerrada, sin nada puesto.
    const EmergencyConsole& console = GameWorld::Emergency();
    Check(L"la sala de emergencia arranca cerrada y sin tocar",
          !console.IsOpen() && !console.KeysIn() && console.SwitchesOn() == 0 && !console.CoverLifted() &&
              console.Purged() == PurgeResult::None,
          console.IsOpen() ? L"ABIERTA" : L"cerrada");
}

} // namespace

class R6bCheck : public IScript {
public:
    void OnUpdate(float delta) override {
        ++m_frames;
        m_gameT += delta;

        if (m_frames == 5) {
            GridChecks();
            ReactorChecks();
            ConsoleChecks();
            PurgeSeamChecks();
            // La costura de GameWorld: el reactor de la partida lee ESTE tablero.
            Check(L"el reactor de la partida lee el tablero de GameWorld",
                  GameWorld::Sim().Routing() == &GameWorld::Routing(),
                  GameWorld::Sim().Routing() ? L"atado" : L"sin tablero");
        }

        // Las vistas y las pantallas de la sala se registran en su primer frame y
        // las pantallas se encienden ahi; su arranque dura 1,9 s. A los dos
        // segundos de juego ya esta todo en su sitio.
        if (!m_roomChecked && m_gameT >= 2.5f) {
            m_roomChecked = true;
            RoomChecks();
        }

        switch (m_step) {
            case Step::Waiting:
                WaitForWindow();
                break;
            case Step::Holding:
                Hold();
                break;
            case Step::Done:
                break;
        }
    }

    void OnDestroy() override {
        // Una corrida corta puede terminar con el tablero en juego. La partida
        // siguiente lo resetea igual (`GameWorld::Reset`), pero dejarlo puesto
        // es dejarle a otro una ruta cortada que no pidio.
        if (m_step == Step::Holding) GameWorld::Routing().Stop();
    }

private:
    enum class Step { Waiting, Holding, Done };

    // Cuanto se deja el tablero en pantalla. Largo a proposito: es tambien la
    // ventana en la que una captura del panel Juego lo encuentra, y el monitor
    // derecho se enciende a un momento de la fase 1 que varia un poco.
    static constexpr float kHoldSeconds = 8.0f;

    MonitorScreen* RightMonitor() {
        const GameObject* node = FindByPath(SceneService::Roots(), kRightMonitor);
        return dynamic_cast<MonitorScreen*>(Monitors::Find(node));
    }

    void WaitForWindow() {
        const ReactorSim& sim = GameWorld::Sim();
        // Llego tarde: el escudo ya existe y cortar la ruta lo cocinaria. No se
        // fuerza nada - se dice, y la corrida sigue.
        if (sim.shieldOnline) {
            Check(L"el monitor derecho muestra el tablero en juego", false,
                  L"no hubo ventana: el escudo se encendio antes que el monitor");
            m_step = Step::Done;
            return;
        }
        MonitorScreen* monitor = RightMonitor();
        if (!monitor || monitor->CurrentState() != MonitorScreen::State::Live) return;

        const GameObject* node = FindByPath(SceneService::Roots(), kRightMonitor);
        Interactable* target = GameWorld::Find(node);
        m_offBefore = target && !target->InteractEnabled();

        // Un tablero que se ve: cuatro canales quemados y el camino cortado.
        CoolantGrid& grid = GameWorld::Routing();
        grid.Start();
        grid.Seed(17);
        for (int i = 0; i < 4; ++i) grid.BurnOne();
        // Y el camino cortado a mano: dos bancos vecinos con los canales a dos
        // filas de distancia, que la regla de vecinos no deja pasar. El quemado
        // casi nunca corta solo - de eso se trata, el jugador tiene que poder
        // rehacerlo - asi que sin esto la pantalla mostraria un tablero sano.
        for (int c = 0; c + 1 < CoolantGrid::kCols && grid.Flow(); ++c) {
            if (!grid.IsBurned(c, 0) && !grid.IsBurned(c + 1, 2)) {
                grid.Select(c, 0);
                grid.Select(c + 1, 2);
            } else if (!grid.IsBurned(c, 2) && !grid.IsBurned(c + 1, 0)) {
                grid.Select(c, 2);
                grid.Select(c + 1, 0);
            }
        }
        m_cutAtStart = !grid.Flow();
        m_onDuring = target && target->InteractEnabled();
        m_routeBefore = GameWorld::Sim().route;
        m_t0 = m_gameT;
        m_step = Step::Holding;
        Log::Info(L"[r6b] tablero en pantalla a los " + Num(m_gameT) + L" s de juego (" +
                  Num(grid.BurnedCount()) + L" quemados, caudal " + (grid.Flow() ? L"si" : L"no") +
                  L"), durante " + Num(kHoldSeconds) + L" s");
    }

    void Hold() {
        if (m_gameT - m_t0 < kHoldSeconds) return;
        const float routeAfter = GameWorld::Sim().route;

        const GameObject* node = FindByPath(SceneService::Roots(), kRightMonitor);
        Interactable* target = GameWorld::Find(node);
        GameWorld::Routing().Stop();
        const bool offAfter = target && !target->InteractEnabled();
        m_step = Step::Done;

        Check(L"el monitor derecho es clicable solo con el tablero en juego",
              m_offBefore && m_onDuring && offAfter,
              L"antes=" + Num(m_offBefore ? 0 : 1) + L", con tablero=" + Num(m_onDuring ? 1 : 0) +
                  L", despues=" + Num(offAfter ? 0 : 1));
        Check(L"el reactor de la partida siente el corte", m_cutAtStart && routeAfter < 0.05f,
              L"ruta " + Num(m_routeBefore) + L" -> " + Num(routeAfter) + L" en " + Num(kHoldSeconds) +
                  L" s");
    }

    bool m_roomChecked = false;
    Step m_step = Step::Waiting;
    int m_frames = 0;
    float m_gameT = 0.0f;
    float m_t0 = 0.0f;
    float m_routeBefore = 0.0f;
    bool m_offBefore = false;
    bool m_onDuring = false;
    bool m_cutAtStart = false;
};

AN0NALY_REGISTER_CHECK(R6bCheck)

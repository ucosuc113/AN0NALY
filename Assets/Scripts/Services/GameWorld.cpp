#include "GameWorld.h"

#include "EndingToast.h"

#include "SaveData.h"

namespace anomaly {

namespace {

// Estaticas de funcion y no de espacio de nombres, por la misma razon que
// `ScriptRegistry()` del motor: el orden de inicializacion estatica entre los
// .cpp de un mismo DLL no esta definido, y aqui hay scripts que se registran
// durante `OnStart` - o sea despues - pero tambien un `ReactorSim` que quiere
// tener su `ControlPanel` desde el primer uso. Con estaticas de funcion, el
// primero que pregunta las construye.

ControlPanel& PanelStorage() {
    static ControlPanel panel;
    return panel;
}

CrisisWatch& CrisisStorage() {
    static CrisisWatch watch;
    return watch;
}

EmergencyConsole& EmergencyStorage() {
    static EmergencyConsole console;
    return console;
}

CoolantGrid& RoutingStorage() {
    static CoolantGrid grid;
    return grid;
}

bool& Sandbox() {
    static bool sandbox = false;
    return sandbox;
}

const char* EndingsFile() { return Sandbox() ? "endings-test.cfg" : "endings.cfg"; }

Endings& EndingsStorage() {
    static Endings endings;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        std::string text;
        if (SaveData::Read(EndingsFile(), text)) endings.Deserialize(text);
    }
    return endings;
}

ReactorSim& SimStorage() {
    static ReactorSim sim(&PanelStorage());
    return sim;
}

std::unordered_map<const strace::GameObject*, Interactable*>& Registry() {
    static std::unordered_map<const strace::GameObject*, Interactable*> registry;
    return registry;
}

} // namespace

ControlPanel& GameWorld::Panel() { return PanelStorage(); }
CoolantGrid& GameWorld::Routing() { return RoutingStorage(); }
CrisisWatch& GameWorld::Crisis() { return CrisisStorage(); }
EmergencyConsole& GameWorld::Emergency() { return EmergencyStorage(); }
Endings& GameWorld::EndingsLedger() { return EndingsStorage(); }

bool GameWorld::UnlockEnding(const std::string& id) {
    Endings& endings = EndingsStorage();
    if (!endings.Unlock(id)) return false;
    SaveData::Write(EndingsFile(), endings.Serialize());
    EndingToast::Push(id);
    return true;
}

void GameWorld::ResetEndings() {
    Endings& endings = EndingsStorage();
    endings.Reset();
    SaveData::Write(EndingsFile(), endings.Serialize());
}

void GameWorld::SetEndingsSandbox(bool sandbox) {
    if (Sandbox() == sandbox) return;
    Sandbox() = sandbox;
    std::string text;
    Endings& endings = EndingsStorage();
    if (SaveData::Read(EndingsFile(), text)) {
        endings.Deserialize(text);
    } else {
        endings.Reset();
    }
}

EmergencyInputs GameWorld::EmergencyNow() {
    const ReactorSim& sim = Sim();
    EmergencyInputs in;
    in.temp = sim.temp;
    in.reactorPurged = sim.purged;
    in.emergencyAvailable = CrisisStorage().EmergencyAvailable(sim.temp);
    return in;
}

ReactorSim& GameWorld::Sim() {
    ReactorSim& sim = SimStorage();
    // Por si `Reset()` corrio antes de que nadie pidiera el panel: el puntero
    // se vuelve a atar aqui, que es barato y no puede quedar viejo.
    sim.SetPanel(&PanelStorage());
    sim.SetRouting(&RoutingStorage());
    return sim;
}

void GameWorld::Reset() {
    ControlPanel& panel = PanelStorage();
    panel.Reset();
    // Las conexiones tambien: las hace `GameRoot` en cada OnStart, y sin
    // limpiarlas la segunda partida tendria dos copias de cada manejador -
    // la fase 1 encenderia los lasers dos veces, que no se nota, y el HUD se
    // dibujaria dos veces, que si.
    panel.phaseStarted.Clear();
    panel.phaseCompleted.Clear();
    panel.phaseReady.Clear();
    panel.coverOpening.Clear();
    panel.levelChanged.Clear();
    panel.leversUnlocked.Clear();

    // El tablero, fuera de juego y entero. Sus eventos tambien se limpian, por
    // lo mismo que los del panel.
    CoolantGrid& routing = RoutingStorage();
    routing.Reset();
    routing.flowChanged.Clear();
    routing.burned.Clear();
    routing.selected.Clear();

    CrisisStorage().Reset();
    EmergencyStorage().Reset();

    ReactorSim& sim = SimStorage();
    sim.Reset();
    sim.statusChanged.Clear();
    sim.SetPanel(&panel);
    sim.SetRouting(&routing);

    // El registro NO se vacia aqui. Los scripts se anotan en su propio
    // OnStart, y el orden entre este Reset y esos OnStart no esta definido:
    // vaciarlo aqui podria borrar a los que ya se anotaron. Cada script se
    // borra solo en OnDestroy, que es el unico momento en que se sabe que ese
    // objeto ya no esta.
}

void GameWorld::Register(const strace::GameObject* node, Interactable* target) {
    if (!node || !target) return;
    Registry()[node] = target;
}

void GameWorld::Unregister(const strace::GameObject* node) {
    if (!node) return;
    Registry().erase(node);
}

Interactable* GameWorld::Find(const strace::GameObject* node) {
    if (!node) return nullptr;
    const auto it = Registry().find(node);
    return it == Registry().end() ? nullptr : it->second;
}

int GameWorld::RegisteredCount() { return static_cast<int>(Registry().size()); }

const std::vector<std::string>& GameWorld::InteractableScripts() {
    static const std::vector<std::string> names = {"PhaseButton", "LeverHandle", "PanelDesk",
                                                   "CrtTerminal", "MonitorRight",
                                                   "MonitorCentral", "MonitorLeft",
                                                   "EmergencyButton", "FocusTarget"};
    return names;
}

} // namespace anomaly

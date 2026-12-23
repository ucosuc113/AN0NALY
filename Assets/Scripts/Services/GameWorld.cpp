#include "GameWorld.h"
#include "EndingToast.h"
#include "SaveData.h"
namespace anomaly {
namespace {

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

}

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
    sim.SetPanel(&PanelStorage());
    sim.SetRouting(&RoutingStorage());
    return sim;
}

void GameWorld::Reset() {
    ControlPanel& panel = PanelStorage();
    panel.Reset();
    panel.phaseStarted.Clear();
    panel.phaseCompleted.Clear();
    panel.phaseReady.Clear();
    panel.coverOpening.Clear();
    panel.levelChanged.Clear();
    panel.leversUnlocked.Clear();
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
                                                   "EmergencyButton", "FocusTarget", "MapaBoton", "MandoFase1", "MandoFase2", "MandoFase3"};
    return names;
}

}

#include "EmergencyConsole.h"

#include "../Data/CrisisTuning.h"

namespace anomaly {

using namespace anomaly::crisis;

void EmergencyConsole::Reset() { *this = EmergencyConsole{}; }

bool EmergencyConsole::Open(const EmergencyInputs& in) {
    if (!CanOpen(in)) return false;
    m_open = true;
    return true;
}

bool EmergencyConsole::InsertKeys() {
    if (!CanInsertKeys()) return false;
    m_keysIn = true;
    return true;
}

bool EmergencyConsole::CanFlip(int index) const {
    return m_open && m_keysIn && index >= 0 && index < kSwitches && m_switchesOn == index;
}

bool EmergencyConsole::Flip(int index, const EmergencyInputs& in) {
    if (!CanFlip(index)) return false;
    m_switchesOn = index + 1;
    if (m_switchesOn >= kSwitches) {
        // Va por TEMPERATURA y no por reloj, como el resto de los finales: asi
        // el jugador lo ve venir en la barra del monitor de arriba de esta misma
        // sala, que marca justo este umbral.
        m_shutdown = in.temp > kShutdownMaxTemp ? ShutdownResult::Detonation : ShutdownResult::Disarm;
    }
    return true;
}

bool EmergencyConsole::LiftCover() {
    if (!CanLiftCover()) return false;
    m_coverLifted = true;
    return true;
}

bool EmergencyConsole::PurgeReady(const EmergencyInputs& in) {
    return !in.reactorPurged && in.temp > kPurgeUnlockTemp;
}

bool EmergencyConsole::CanPurge(const EmergencyInputs& in) const {
    return m_coverLifted && m_purge == PurgeResult::None && PurgeReady(in);
}

PurgeResult EmergencyConsole::Purge(const EmergencyInputs& in) {
    if (!CanPurge(in)) return PurgeResult::None;
    m_purge = in.temp <= kPurgeSafeTemp ? PurgeResult::Holds : PurgeResult::Fails;
    return m_purge;
}

Lamp EmergencyConsole::KeyLamp() const {
    if (m_keysIn) return Lamp::Active;
    return CanInsertKeys() ? Lamp::Ready : Lamp::Blocked;
}

Lamp EmergencyConsole::SwitchLamp(int index) const {
    if (index < m_switchesOn) return Lamp::Active;
    return CanFlip(index) ? Lamp::Ready : Lamp::Blocked;
}

} // namespace anomaly

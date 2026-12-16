#include "ReactorSim.h"

#include "../Data/PanelTuning.h"

#include <algorithm>
#include <cmath>

namespace anomaly {

namespace {

using namespace tuning;

constexpr float kPi = 3.14159265358979323846f;

float Lerp(float a, float b, float t) { return a + (b - a) * t; }

// `move_toward` de Godot: acercar a `goal` como mucho `step`.
float MoveToward(float value, float goal, float step) {
    if (std::fabs(goal - value) <= step) return goal;
    return value + (goal > value ? step : -step);
}

// `_approach` del original: acerca `value` a `goal` con constante de tiempo
// `tau` (segundos). Exponencial y no lineal a proposito - con un delta
// variable, un acercamiento lineal depende de los FPS y este no.
float Approach(float value, float goal, float tau, float delta) {
    return Lerp(value, goal, 1.0f - std::exp(-delta / std::max(tau, 0.001f)));
}

// `ease(x, 0.5)` de Godot. Para una curva entre 0 y 1 la formula es
// 1 - pow(1 - x, 1/curve); con 0.5 queda 1 - (1 - x)^2, o sea un ease-out
// cuadratico. Se escribe asi y no con pow para que se vea que es eso.
float EaseOutQuad(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    const float inv = 1.0f - x;
    return 1.0f - inv * inv;
}

} // namespace

const char* ReactorStatusName(ReactorStatus status) {
    switch (status) {
        case ReactorStatus::Standby: return "STANDBY";
        case ReactorStatus::EmittersOnline: return "EMITTERS ONLINE";
        case ReactorStatus::ShieldForming: return "SHIELD FORMING";
        case ReactorStatus::ShieldStable: return "SHIELD STABLE";
        case ReactorStatus::SingularityForming: return "SINGULARITY FORMING";
        case ReactorStatus::SingularityStable: return "SINGULARITY STABLE";
        case ReactorStatus::ShieldDegrading: return "SHIELD DEGRADING";
        case ReactorStatus::CoreOverheat: return "CORE OVERHEAT";
        case ReactorStatus::CoreSupercooled: return "CORE SUPERCOOLED";
        case ReactorStatus::Critical: return "CRITICAL";
        case ReactorStatus::Meltdown: return "MELTDOWN";
        case ReactorStatus::Stabilizing: return "STABILIZING";
        case ReactorStatus::CryoLock: return "CRYO LOCK";
    }
    return "?";
}

void ReactorSim::Reset() {
    lasersOnline = shieldOnline = singularityOnline = false;
    shieldForming = singularityForming = false;

    meltdown = 0.0f;
    meltdownEta = -1.0f;
    stabilizing = 0.0f;
    frozen = 0.0f;

    latGoal = latPower = diaGoal = diaPower = 0.0f;
    fanGoal = fanRpm = injection = 0.0f;
    temp = kAmbientTemp;
    coolant = 0.0f;
    route = 1.0f;

    purged = false;
    purgeT = 0.0f;
    purgeTime = kDefaultPurgeSeconds;
    quenchHolds = true;

    shieldDensity = shieldStress = 0.0f;
    shieldIntegrity = 100.0f;
    discSaturation = discTemp = discSpin = 0.0f;
    coreMass = coreSpin = coreCharge = coreMisalign = coreFlux = 0.0f;
    generation = 0.0f;
    instability = 0.0f;

    m_status = ReactorStatus::Standby;
    m_history.clear();
    m_historyT = 0.0f;
    m_time = 0.0f;
}

void ReactorSim::OnPhaseCompleted(int phase) {
    switch (phase) {
        case 1: lasersOnline = true; break;
        case 2: shieldOnline = true; break;
        case 3: singularityOnline = true; break;
        default: break;
    }
}

void ReactorSim::Purge(float seconds, bool holds) {
    if (purged) return;
    purged = true;
    quenchHolds = holds;
    purgeTime = seconds;
    purgeT = 0.0f;
}

int ReactorSim::LevelOf(Lever lever) const {
    return m_panel ? m_panel->Level(lever) : kLevelMin;
}

void ReactorSim::Tick(float delta) {
    m_time += delta;
    const int lat = LevelOf(Lever::Lateral);
    const int dia = LevelOf(Lever::Diagonal);
    const int fans = LevelOf(Lever::Fans);
    const int cool = LevelOf(Lever::Shield);

    // Lasers: la potencia sigue al objetivo a velocidad fija (se ve el retraso).
    latGoal = lasersOnline ? kLateralPerLevel * static_cast<float>(lat) : 0.0f;
    diaGoal = lasersOnline ? kDiagonalPerLevel * static_cast<float>(dia) : 0.0f;
    latPower = MoveToward(latPower, latGoal, kLateralRate * delta);
    diaPower = MoveToward(diaPower, diaGoal, kDiagonalRate * delta);

    // Purgado: los ventiladores no vuelven nunca.
    fanGoal = purged ? 0.0f
                     : (lasersOnline ? kFanBaseRpm + kFanPerLevel * static_cast<float>(fans) : 0.0f);
    fanRpm = MoveToward(fanRpm, fanGoal, kFanRate * delta);
    injection = (latPower + diaPower) * kInjectionPerPower;

    // Refrigeracion del escudo: con la ruta cortada no llega caudal.
    const bool routed = !m_routing || !m_routing->Active() || m_routing->Flow();
    route = Approach(route, routed ? 1.0f : 0.0f, kRouteTau, delta);
    const float coolantGoal =
        purged ? 0.0f
               : (shieldOnline ? (kCoolantPerLevel * static_cast<float>(cool) + kCoolantBase) * route
                               : 0.0f);
    coolant = MoveToward(coolant, coolantGoal, kCoolantRate * delta);
    const float cooling = 1.0f + fanRpm * kCoolingPerFanRpm + coolant * kCoolingPerCoolant;

    // Balance termico: los lasers calientan, los ventiladores y el caudal se
    // lo llevan, y el caudal ademas empuja hacia abajo (criogenico).
    float tempGoal = kAmbientTemp + (latPower * kHeatPerLateral + diaPower * kHeatPerDiagonal) / cooling;
    tempGoal = std::max(tempGoal - coolant * kCryoPower, kCryoFloor);
    tempGoal += meltdown * kMeltdownHeat;

    // Piso del derretimiento: la temperatura sigue al reloj de la pista y no a
    // como quedaron las palancas. Los umbrales de la sala de emergencia son
    // temperaturas, y asi caen siempre en el mismo momento del derretimiento:
    // 16.5K al arrancar, 39K en el no retorno.
    if (meltdown > 0.0f) {
        tempGoal = std::max(tempGoal, kMeltdownFloor + meltdown * kMeltdownSpan);
    }

    // El golpe de la purga. Son las reservas ENTERAS de la instalacion cayendo
    // sobre el nucleo: mientras caen mandan sobre todo lo demas.
    if (purged) {
        purgeT += delta;
        const float k = std::clamp(purgeT / std::max(purgeTime, 0.001f), 0.0f, 1.0f);
        if (quenchHolds) {
            // Alcanzo: baja hasta el fondo y se queda.
            tempGoal = Lerp(tempGoal, kCryoFloor, EaseOutQuad(k));
        } else {
            // No alcanzo: el frenazo pega fuerte y se agota solo. Queda un
            // nucleo sin refrigeracion y sin reservas.
            tempGoal = Lerp(tempGoal, tempGoal * 0.28f, std::sin(k * kPi));
        }
        tempGoal = std::max(tempGoal, kCryoFloor);
    }
    tempGoal = Lerp(tempGoal, kStabilizeTemp, stabilizing);
    tempGoal = Lerp(tempGoal, kCryoFloor, frozen);
    temp = Approach(temp, tempGoal, meltdown <= 0.0f ? kTempTau : kTempTauMeltdown, delta);

    // Escudo.
    if (shieldOnline) {
        shieldStress = Approach(shieldStress,
                                (latPower * 0.05f + diaPower * 0.09f + temp * 0.0015f) *
                                    (1.6f - coolant / 100.0f),
                                2.5f, delta);
        if (shieldStress > 100.0f) {
            shieldIntegrity -= (shieldStress - 100.0f) * 0.02f * delta;
        } else if (shieldStress < 80.0f) {
            shieldIntegrity += 0.8f * delta;
        }
        shieldIntegrity -= meltdown * 0.35f * delta;
        // Sin caudal el escudo se cocina.
        shieldIntegrity -= (1.0f - route) * 1.8f * delta;
        shieldIntegrity += stabilizing * 6.0f * delta;
        shieldIntegrity = std::clamp(shieldIntegrity, 0.0f, 100.0f);
        shieldDensity = Approach(shieldDensity,
                                 std::clamp(100.0f - shieldStress * 0.25f, 5.0f, 100.0f) *
                                     shieldIntegrity / 100.0f,
                                 1.5f, delta);
    } else {
        shieldDensity = Approach(shieldDensity, 0.0f, 1.0f, delta);
    }

    // Singularidad y disco.
    if (singularityOnline) {
        coreMass += diaPower * 0.0008f * delta;
        coreSpin = Approach(coreSpin,
                            (latPower * 880.0f + diaPower * 310.0f) * (1.0f + meltdown * 2.0f) *
                                (1.0f - frozen),
                            3.0f, delta);
        coreCharge = Approach(coreCharge, static_cast<float>(dia - lat) * 12.0f, 2.0f, delta);
        coreMisalign = Approach(coreMisalign,
                                std::fabs(static_cast<float>(lat - dia)) * 120.0f +
                                    (100.0f - shieldIntegrity) * 3.0f,
                                2.0f, delta);
        coreFlux = Approach(coreFlux, (latPower + diaPower) * coreSpin * 1e-6f, 1.5f, delta);
        discSaturation =
            Approach(discSaturation, std::clamp((latPower + diaPower) / 16.0f, 0.0f, 100.0f), 3.0f, delta);
        discTemp = Approach(discTemp, temp * 8.5f, 3.0f, delta);
        discSpin = Approach(discSpin, coreSpin * 0.085f, 3.0f, delta);
        coreMass += meltdown * 4.0f * delta;
        generation = Approach(generation,
                              (latPower + diaPower) * 3600.0f * (0.5f + discSaturation / 200.0f), 2.0f,
                              delta);
    } else {
        generation = Approach(generation, (latPower + diaPower) * 1.8f, 1.0f, delta);
    }

    instability = std::clamp(std::max((temp - 6000.0f) / 12000.0f,
                                      std::max(shieldOnline ? (100.0f - shieldIntegrity) / 100.0f : 0.0f,
                                               coreMisalign / 1500.0f)),
                             0.0f, 1.0f);
    instability = std::max(instability, meltdown);
    instability *= (1.0f - stabilizing) * (1.0f - frozen);
    UpdateStatus();

    m_historyT += delta;
    while (m_historyT >= kHistoryStep) {
        m_historyT -= kHistoryStep;
        m_history.push_back(HistorySample{latPower / kHistoryLateralFull, diaPower / kHistoryDiagonalFull,
                                          std::clamp(temp / kHistoryTempFull, 0.0f, 1.0f),
                                          coolant / kHistoryCoolantFull});
        if (static_cast<int>(m_history.size()) > kHistorySize) m_history.pop_front();
    }
}

void ReactorSim::UpdateStatus() {
    // El orden importa y es el del original: cada comprobacion PISA a la
    // anterior, asi que lo de mas abajo manda. Reescribir esto como una cadena
    // de else-if cambiaria el juego - MELTDOWN tiene que ganarle a CORE
    // OVERHEAT aunque las dos condiciones sean ciertas a la vez, que es justo
    // lo que pasa durante el derretimiento.
    ReactorStatus s = ReactorStatus::Standby;
    if (lasersOnline) s = ReactorStatus::EmittersOnline;
    if (shieldOnline) s = shieldForming ? ReactorStatus::ShieldForming : ReactorStatus::ShieldStable;
    if (singularityForming) s = ReactorStatus::SingularityForming;
    if (singularityOnline) s = ReactorStatus::SingularityStable;
    if (shieldOnline && shieldIntegrity < 70.0f) s = ReactorStatus::ShieldDegrading;
    if (temp > kHotTemp) s = ReactorStatus::CoreOverheat;
    if (temp < kColdTemp) s = ReactorStatus::CoreSupercooled;
    if (instability > 0.85f) s = ReactorStatus::Critical;
    if (meltdown > 0.0f) s = ReactorStatus::Meltdown;
    if (stabilizing > 0.0f) s = ReactorStatus::Stabilizing;
    if (frozen > 0.0f) s = ReactorStatus::CryoLock;

    if (s == m_status) return;
    m_status = s;
    statusChanged.Emit(s);
}

int ReactorSim::Alarm() const {
    switch (m_status) {
        case ReactorStatus::Critical:
        case ReactorStatus::Meltdown: return 2;
        case ReactorStatus::ShieldDegrading:
        case ReactorStatus::CoreOverheat: return 1;
        default: return 0;
    }
}

} // namespace anomaly

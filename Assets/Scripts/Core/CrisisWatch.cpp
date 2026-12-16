#include "CrisisWatch.h"

#include "../Data/CrisisTuning.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace anomaly {

using namespace anomaly::crisis;

namespace {

// La temperatura como la canta el panel: con un decimal cuando ya esta frio,
// entera cuando son miles de grados. Es el `_temp_text` del original, y el
// motivo es que 0,3 K y 0 K son cosas muy distintas en el final de
// congelamiento, mientras que 28.431 K y 28.431,2 K son la misma.
std::string TempText(float t) {
    char buffer[32];
    if (t < 100.0f) {
        std::snprintf(buffer, sizeof(buffer), "%.1f", static_cast<double>(t));
    } else {
        std::snprintf(buffer, sizeof(buffer), "%d", static_cast<int>(std::lround(t)));
    }
    return buffer;
}

std::string Format(const char* fmt, int value) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), fmt, value);
    return buffer;
}

// Que le falta al jugador para bajar la temperatura. SE DICE, no se adivina: es
// el `_cooling_hint` del original y es la diferencia entre una crisis que se
// puede resolver y una que se sufre.
std::string CoolingHint(bool breach, int fans, int coolant) {
    if (breach) return "RAISE SHIELD COOLANT";
    if (fans < 5 || coolant < 5) return "MORE FANS / SHIELD COOLANT";
    return "CUT LASER POWER";
}

} // namespace

const char* CrisisStepName(CrisisStep step) {
    switch (step) {
        case CrisisStep::Quiet: return "quiet";
        case CrisisStep::Supercooled: return "supercooled";
        case CrisisStep::CryoLock: return "cryo-lock";
        case CrisisStep::CryoLockLost: return "cryo-lock-lost";
        case CrisisStep::ThermalWarning: return "thermal-warning";
        case CrisisStep::CoreOverheat: return "core-overheat";
        case CrisisStep::ShieldBreach: return "shield-breach";
        case CrisisStep::ContainmentFail: return "containment-failure";
        case CrisisStep::Recovering: return "recovering";
    }
    return "?";
}

float CrisisWatch::Random(float lo, float hi) {
    // Un LCG de los de toda la vida. Alcanza de sobra para espaciar crujidos y
    // es reproducible, que es lo unico que se le pide.
    m_seed = m_seed * 1664525u + 1013904223u;
    const float unit = static_cast<float>((m_seed >> 8) & 0xFFFFFFu) / 16777215.0f;
    return lo + (hi - lo) * unit;
}

void CrisisWatch::Reset() {
    m_report = CrisisReport{};
    m_outcome = CrisisOutcome::None;
    m_freezeT = 0.0f;
    m_heatT = 0.0f;
    m_cooldown = 0.0f;
    m_tickT = 0.0f;
    m_creakT = 0.0f;
    m_seed = 0x5be1u;
}

bool CrisisWatch::EmergencyAvailable(float temp) const {
    return m_outcome == CrisisOutcome::Meltdown || m_heatT > 0.0f || temp > kWarnTemp;
}

void CrisisWatch::Hold(float seconds) { m_cooldown = std::max(m_cooldown, seconds); }

float CrisisWatch::FreezeProgress() const {
    return std::clamp(m_freezeT / kFreezeHold, 0.0f, 1.0f);
}

float CrisisWatch::MeltdownProgress() const {
    return std::clamp(m_heatT / kMeltdownHold, 0.0f, 1.0f);
}

void CrisisWatch::Quiet() {
    m_report = CrisisReport{};
    m_report.step = CrisisStep::Quiet;
}

// La sala se queja mientras sube el calor: crujidos sueltos y un parpadeo. El
// espaciado es al azar a proposito - a intervalo fijo se oye como un motor, no
// como una estructura sufriendo.
void CrisisWatch::Strain(float delta) {
    m_creakT -= delta;
    if (m_creakT > 0.0f) return;
    m_creakT = Random(kCreakMin, kCreakMax);
    m_report.creak = true;
}

// Los bips de la cuenta atras: se aceleran y suben de tono. Que el tono suba
// junto con el ritmo es lo que hace que los ultimos cinco segundos se sientan
// distintos de los primeros cinco sin que haya que mirar el numero.
void CrisisWatch::WarningTick(float delta, float left) {
    m_tickT -= delta;
    if (m_tickT > 0.0f) return;
    m_tickT = left > kTickFastFrom ? kTickSlow : kTickFast;
    m_report.tick = true;
    m_report.tickPitch = 1.0f + (kFinalCount - left) * 0.04f;
}

CrisisOutcome CrisisWatch::Tick(float delta, const CrisisInputs& in) {
    if (m_outcome != CrisisOutcome::None) return CrisisOutcome::None;

    m_cooldown = std::max(m_cooldown - delta, 0.0f);

    // Los eventos son de ESTE frame, asi que se apagan ANTES DE CUALQUIER SALIDA.
    // El texto y la barra NO se limpian aqui: cada rama los reescribe entera, y
    // el frame en que nada aplica lo hace `Quiet()` al final.
    //
    // Que esto vaya antes del corte por cinematica no es cosmetico: el informe se
    // sigue leyendo durante la cinematica (quien lo lee no sabe que hay una), asi
    // que un crujido que quedara encendido se dispararia UNA VEZ POR FRAME
    // mientras la cinematica durara - una sacudida continua y un parpadeo
    // continuo, justo encima de un plano de camara.
    m_report.creak = false;
    m_report.tick = false;

    // Con una cinematica en curso no se vigila y TAMPOCO se limpia el aviso: al
    // volver, la cuenta sigue donde estaba. Borrarla aqui haria que un cambio de
    // vista regalara segundos de contencion.
    if (in.busy) return CrisisOutcome::None;

    // LA SOBRECARGA SI SE LIMPIA AQUI, y esa asimetria con los dos de arriba es
    // la distincion que importa: el crujido y el bip son EVENTOS, y un evento que
    // sobrevive a su frame se repite. La sobrecarga es un ESTADO - los emisores
    // estan tenidos de rojo - y un estado tiene que sobrevivir a una cinematica,
    // porque el nucleo sigue caliente mientras la camara mira a otro lado.
    //
    // Se limpia DESPUES del corte para que las ramas de abajo, que son las unicas
    // que saben cuanto calor hay, la vuelvan a escribir.
    m_report.overload = 0.0f;

    // --- Congelamiento ----------------------------------------------------
    if (in.shieldOnline && in.temp < kCryoTemp && m_cooldown <= 0.0f) {
        m_freezeT += delta;
        if (in.purged) {
            // EN SILENCIO, y es del diseno: la purga criogenica no avisa nada.
            // Lo que el jugador ve es la sala apagandose, no un cartel
            // explicandoselo.
            m_report.title.clear();
            m_report.detail.clear();
            m_report.hint.clear();
            m_report.alert = false;
            m_report.progress = -1.0f;
            m_report.step = CrisisStep::CryoLock;
        } else {
            m_report.step = CrisisStep::CryoLock;
            m_report.title = "CRYO LOCK";
            m_report.detail = "CORE " + TempText(in.temp) + " K";
            m_report.hint = Format("HOLD BELOW %d K", static_cast<int>(kCryoTemp));
            m_report.alert = false;
            m_report.progress = m_freezeT / kFreezeHold;
        }
        if (m_freezeT >= kFreezeHold) {
            m_outcome = CrisisOutcome::Freeze;
            return CrisisOutcome::Freeze;
        }
        return CrisisOutcome::None;
    }

    // Se calento antes de tiempo: la cuenta retrocede en vez de perderse.
    if (m_freezeT > 0.0f) {
        m_freezeT = std::max(m_freezeT - delta * kFreezeLossRate, 0.0f);
        m_report.step = CrisisStep::CryoLockLost;
        m_report.title = "CRYO LOCK LOST";
        m_report.detail = "CORE " + TempText(in.temp) + " K";
        m_report.hint = Format("BELOW %d K TO RESUME", static_cast<int>(kCryoTemp));
        m_report.alert = false;
        m_report.progress = m_freezeT / kFreezeHold;
        if (m_freezeT <= 0.0f) Quiet();
        return CrisisOutcome::None;
    }

    // --- Sobrecalentamiento -----------------------------------------------
    const bool breach = in.shieldOnline && in.shieldIntegrity < kBrokenShield;
    bool failing = in.temp > kOverheatTemp || breach;

    // Con la purga buena en curso, el nucleo pica un momento antes de
    // desplomarse: se quedo sin refrigeracion y las reservas todavia estan
    // cayendo. Ese pico no cuenta.
    if (in.purged && in.quenchHolds) failing = false;

    if (failing && m_cooldown <= 0.0f) {
        // El escudo roto corre al DOBLE: es una falla mas grave que el calor.
        m_heatT += delta * (breach ? kBreachRate : 1.0f);
        const float left = std::max(kMeltdownHold - m_heatT, 0.0f);
        if (left <= kFinalCount) {
            m_report.step = CrisisStep::ContainmentFail;
            m_report.title = "CONTAINMENT FAILURE";
            m_report.detail = Format("MELTDOWN IN %d", static_cast<int>(std::ceil(left)));
            WarningTick(delta, left);
        } else {
            m_report.step = breach ? CrisisStep::ShieldBreach : CrisisStep::CoreOverheat;
            m_report.title = breach ? "SHIELD BREACH" : "CORE OVERHEAT";
            m_report.detail = Format(
                "CONTAINMENT %d%%", static_cast<int>(std::lround(left / kMeltdownHold * 100.0f)));
        }
        m_report.hint = CoolingHint(breach, in.fans, in.shieldCoolant);
        m_report.alert = true;
        m_report.progress = m_heatT / kMeltdownHold;
        Strain(delta);
        if (m_heatT >= kMeltdownHold) {
            m_outcome = CrisisOutcome::Meltdown;
            return CrisisOutcome::Meltdown;
        }
        return CrisisOutcome::None;
    }

    // Se enfrio a tiempo: la contencion se recupera.
    if (m_heatT > 0.0f) {
        m_heatT = std::max(m_heatT - delta * kRecoverRate, 0.0f);
        m_report.step = CrisisStep::Recovering;
        m_report.title = "CONTAINMENT RECOVERING";
        m_report.detail =
            Format("%d%%", static_cast<int>(std::lround((1.0f - m_heatT / kMeltdownHold) * 100.0f)));
        m_report.hint.clear();
        m_report.alert = false;
        m_report.progress = 1.0f - m_heatT / kMeltdownHold;
        if (m_heatT <= 0.0f) Quiet();
        return CrisisOutcome::None;
    }

    // --- Los dos primeros avisos ------------------------------------------
    //
    // Van DESPUES de las dos ramas con cuenta, y ese orden es del original: con
    // una cuenta corriendo, el cartel tiene que ser el de la cuenta aunque la
    // temperatura tambien cumpla la condicion del aviso suave.

    if (in.shieldOnline && in.temp < kChillTemp && !in.purged) {
        m_report.step = CrisisStep::Supercooled;
        m_report.title = "CORE SUPERCOOLED";
        m_report.detail = "CORE " + TempText(in.temp) + " K";
        m_report.hint = Format("CRYO LOCK BELOW %d K", static_cast<int>(kCryoTemp));
        m_report.alert = false;
        // La barra se llena a medida que el nucleo se acerca al umbral, asi que
        // el congelamiento se ve venir en vez de ocurrir.
        m_report.progress =
            std::clamp((kChillTemp - in.temp) / std::max(kChillTemp - kCryoTemp, 1.0f), 0.0f, 1.0f);
        return CrisisOutcome::None;
    }

    if (in.temp > kWarnTemp) {
        const float heat =
            std::clamp((in.temp - kWarnTemp) / std::max(kOverheatTemp - kWarnTemp, 1.0f), 0.0f, 1.0f);
        m_report.step = CrisisStep::ThermalWarning;
        m_report.title = "THERMAL WARNING";
        m_report.detail = Format("CORE %d K", static_cast<int>(in.temp));
        m_report.hint = CoolingHint(false, in.fans, in.shieldCoolant);
        m_report.alert = false;
        m_report.progress = heat;
        m_report.overload = heat * kWarnOverload;
        Strain(delta);
        return CrisisOutcome::None;
    }

    if (m_report.step != CrisisStep::Quiet) Quiet();
    return CrisisOutcome::None;
}

} // namespace anomaly

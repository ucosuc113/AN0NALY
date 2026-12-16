#include "Meltdown.h"

#include "../Data/MeltdownTuning.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace anomaly::meltdown {

int ActAt(double t) {
    if (t < kActII) return 1;
    if (t < kActIII) return 2;
    return 3;
}

const char* ActName(int act) {
    switch (act) {
        case 1: return "MELTDOWN";
        case 2: return "CONTAINMENT BREACH";
        case 3: return "HORIZON EXPANDING";
        default: return "";
    }
}

float TearEvery(double t, bool violent) {
    const float every = t < kActII ? 15.0f : (t < kActIII ? 10.0f : 5.5f);
    return violent ? every * 0.5f : every;
}

float BurnEvery(double t, bool violent) {
    const float every = t < kActII ? 13.0f : (t < kActIII ? 8.0f : 5.0f);
    return violent ? every * 0.5f : every;
}

float TearWindow(double t) {
    const double k = std::clamp((t - kTearFrom) / (kLockout - kTearFrom), 0.0, 1.0);
    return static_cast<float>(3.4 + (1.5 - 3.4) * k);
}

int WaveEveryBars(double t) { return t < kActIII ? 3 : (t < 150.0 ? 2 : 1); }

float WaveStrength(double t) {
    const double reach = std::clamp((t - kWavesFrom) / (kNoReturn - kWavesFrom), 0.0, 1.0);
    return static_cast<float>(0.35 + 0.65 * reach);
}

float SirenLevel(double t) {
    if (t < 10.0) return kSirenDb;
    if (t >= kNoReturn - 22.0) return kSirenDb + 2.0f;
    const double period = t < kActII ? 4.0 : (t < kActIII ? 3.0 : 2.0);
    return std::fmod(t / kBar, period) < 1.0 ? kSirenDb : -60.0f;
}

std::string AbortGate(double t, const AbortInputs& in) {
    char buf[64];
    // Sin refrigerante ni ventiladores no hay nada que hacer.
    if (in.violent || in.purged) return "COOLANT RESERVES EMPTY";
    if (t >= kLockout) return "CONTAINMENT LOST";
    if (in.coolant < kAbortCoolant) {
        std::snprintf(buf, sizeof buf, "COOLANT %d/%d", static_cast<int>(in.coolant), static_cast<int>(kAbortCoolant));
        return buf;
    }
    if (in.fanRpm < kAbortFanRpm) {
        std::snprintf(buf, sizeof buf, "FANS %d/%d RPM", static_cast<int>(in.fanRpm), static_cast<int>(kAbortFanRpm));
        return buf;
    }
    if (t >= kActII && in.operationalEmitters < kAbortEmitters) {
        std::snprintf(buf, sizeof buf, "NEED %d FIRING EMITTERS (%d)", kAbortEmitters, in.operationalEmitters);
        return buf;
    }
    if (t >= kActIII && in.latPower + in.diaPower > kAbortLaserPower) {
        std::snprintf(buf, sizeof buf, "LASER POWER %d/%d", static_cast<int>(in.latPower + in.diaPower),
                      static_cast<int>(kAbortLaserPower));
        return buf;
    }
    return "";
}

std::string Hint(const std::string& missing, bool cinematic, int offscreenPrompts, bool routingActive, bool flow) {
    if (!cinematic && offscreenPrompts > 0) return "CLAMP FAILING - LOOK OUTSIDE";
    if (routingActive && !flow) return "COOLANT FLOW CUT - RIGHT MONITOR";
    return missing;
}

std::string Clock(float eta) {
    const int s = static_cast<int>(std::ceil(std::max(eta, 0.0f)));
    char buf[16];
    std::snprintf(buf, sizeof buf, "T-%02d:%02d", s / 60, s % 60);
    return buf;
}

const std::vector<HungerEvent>& PreDevour() {
    using K = HungerEvent::Kind;
    static const std::vector<HungerEvent> events = {
        {160.5, K::Lights, 2.0f, {}, ""},
        {167.5, K::Lights, 3.0f, {}, ""},
    };
    return events;
}

const std::vector<HungerEvent>& ClimaxHunger() {
    using K = HungerEvent::Kind;
    static const std::vector<HungerEvent> events = {
        {178.5, K::Wave, 1.6f, {}, ""},
        {180.0, K::Blade, 0.0f, {}, ""},
        {181.4, K::Laser, 0.0f, {0, 1, 2}, ""},
        {182.4, K::Lights, 3.0f, {}, ""},
        {183.9, K::Wave, 1.3f, {}, ""},
        {185.0, K::Laser, 0.0f, {3, 4, 5, 6}, ""},
        {186.6, K::Blade, 0.0f, {}, ""},
        {186.9, K::Blade, 0.0f, {}, ""},
        {187.5, K::Lights, 4.0f, {}, ""},
        {188.2, K::Laser, 0.0f, {0, 1, 2}, ""},
        {189.3, K::Wave, 1.5f, {}, ""},
        {189.6, K::Laser, 0.0f, {6, 5, 4, 3}, ""},
        {190.8, K::Lights, 6.0f, {}, ""},
        {191.9, K::Wave, 1.4f, {}, ""},
        {192.2, K::Prop, 0.0f, {}, "left_monitor"},
        {192.4, K::Laser, 0.0f, {0, 1, 2, 3, 4, 5, 6}, ""},
        {193.2, K::Blade, 0.0f, {}, ""},
        {193.6, K::Prop, 0.0f, {}, "crystal"},
        {194.0, K::Lights, 30.0f, {}, ""},
        {194.6, K::Wave, 1.8f, {}, ""},
        {195.0, K::All, 0.0f, {}, ""},
        {196.0, K::Wave, 2.0f, {}, ""},
        {197.2, K::Wave, 2.0f, {}, ""},
        {198.2, K::Wave, 2.4f, {}, ""},
    };
    return events;
}

double BarAlignedShift(double now, double target) {
    const double raw = target - now;
    return std::round(raw / kBar) * kBar;
}

const char* MeltdownEnding(bool violent, bool detonation) {
    if (detonation) return "detonation";
    return violent ? "failed_freeze" : "meltdown";
}

} // namespace anomaly::meltdown

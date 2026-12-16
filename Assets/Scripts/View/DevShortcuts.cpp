// Atajos de desarrollo. Port de lo esencial de
// `Proyectos godot/AN0MALY/scripts/dev_shortcuts.gd`.
//
//   F1  inicializacion completa: aprieta las tres fases y se saltea sus
//       cinematicas (deja las palancas destapadas y el agujero negro puesto)
//   F2  derretimiento ya, sin recalentar el nucleo a mano
//   F3  adelanta 30 s la pista del derretimiento
//   F5  congelamiento   F6 apagado a tiempo   F7 detonacion   F8 purga fallida
//
// MODO AUTOMATICO, para mirar un final sin jugar cuatro minutos:
//
//   AN0NALY_DEV=init,meltdown,skip:150   en el entorno de la corrida
//
// ejecuta los pasos en orden, cada uno cuando el anterior termino. Es como se
// prueba la coreografia de R6-d: un final entero son 200 s de pista despues de
// 225 s de fases, y nadie puede mirarlo diez veces seguidas. `skip:N` lleva el
// reloj de la pista al segundo N (redondeado a compases).
//
// SOLO EN DEBUG. Un Build compila los scripts en Release, con NDEBUG, y ahi este
// script no hace nada: no hay riesgo de que llegue al juego publicado. Es la
// misma garantia que daba `OS.is_debug_build()`.

#include "../Core/Meltdown.h"
#include "../Direction/CrisisControl.h"
#include "../Direction/PhaseClock.h"
#include "../Services/AlertOverlay.h"
#include "../Services/GameWorld.h"
#include "../Services/Music.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Input/InputService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/Text.h"

#include <chrono>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;

namespace {

void Say(const std::string& text) {
    Log::Info(L"[dev] " + Utf8ToWide(text));
    AlertOverlay::FlashBanner("DEV: " + text, 2.0f);
}

double RealSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

} // namespace

class DevShortcuts : public IScript {
public:
    void OnStart() override {
#ifdef NDEBUG
        m_enabled = false;
        return;
#else
        InputActions& in = InputService::Actions();
        in.BindKey("dev_init", Key::F1);
        in.BindKey("dev_meltdown", Key::F2);
        in.BindKey("dev_skip", Key::F3);
        in.BindKey("dev_freeze", Key::F5);
        in.BindKey("dev_shutdown", Key::F6);
        in.BindKey("dev_detonation", Key::F7);
        in.BindKey("dev_purge", Key::F8);
        PhaseClock::Skipping() = false;
        if (const char* env = std::getenv("AN0NALY_DEV")) {
            std::stringstream ss(env);
            std::string step;
            while (std::getline(ss, step, ',')) {
                if (!step.empty()) m_script.push_back(step);
            }
            if (!m_script.empty()) {
                Log::Info(L"[dev] guion automatico: " + Utf8ToWide(env));
                StartCoroutine(RunScript(), gameObject);
            }
        }
#endif
    }

    void OnDestroy() override { PhaseClock::Skipping() = false; }

    void OnUpdate(float) override {
        if (!m_enabled) return;
        InputActions& in = InputService::Actions();
        if (in.Pressed("dev_init")) StartCoroutine(Init(), gameObject);
        if (in.Pressed("dev_meltdown")) Crisis(CrisisCommand::Meltdown, "DERRETIMIENTO FORZADO");
        if (in.Pressed("dev_skip")) SkipTo(Music::TrackTime() + 30.0);
        if (in.Pressed("dev_freeze")) Crisis(CrisisCommand::Freeze, "CONGELAMIENTO FORZADO");
        if (in.Pressed("dev_shutdown")) Crisis(CrisisCommand::Shutdown, "APAGADO FORZADO");
        if (in.Pressed("dev_detonation")) Crisis(CrisisCommand::Detonation, "DETONACION FORZADA");
        if (in.Pressed("dev_purge")) Crisis(CrisisCommand::Purge, "PURGA FALLIDA");
    }

private:
    void Crisis(CrisisCommand c, const char* what) {
        if (GameWorld::Panel().LeversLocked()) {
            Say("FALTA INICIALIZAR (F1)");
            return;
        }
        Say(what);
        CrisisControl::Request(c);
    }

    void SkipTo(double target) {
        if (!Music::TrackLive() || Music::TrackTime() < 0.0) {
            Say("NO HAY PISTA SONANDO");
            return;
        }
        // Se salta el sonido y no solo el reloj, o la cancion queda atrasada
        // respecto de lo que se ve.
        Music::SkipDecoded(L"Assets/Audio/KineticEnergy.mp3", target);
        Say("PISTA EN " + std::to_string(static_cast<int>(Music::TrackTime())) + " s");
    }

    // F1: aprieta las tres fases y se saltea sus cinematicas.
    Co Init() {
        ControlPanel& panel = GameWorld::Panel();
        if (m_busy) co_return;
        if (!panel.LeversLocked()) {
            Say("YA ESTA INICIALIZADO");
            co_return;
        }
        m_busy = true;
        Say("SALTEANDO INICIALIZACION");
        const double guard = RealSeconds() + 120.0;
        for (int next = 1; next <= 3 && RealSeconds() < guard;) {
            const ButtonState st = panel.StateOf(next);
            if (st == ButtonState::Done) {
                ++next;
                continue;
            }
            if (st == ButtonState::Ready) panel.PressPhase(next);
            if (panel.StateOf(next) != ButtonState::Running) {
                // Todavia se esta corriendo la tapa del boton anterior.
                co_await NextFrame();
                continue;
            }
            // En curso - la apreto esta consola u otro (una prueba que recorre
            // la sala, por ejemplo): se saltea igual. La fase 1 va por
            // temporizadores (unos 15 s); las 2 y 3 esperan su pista.
            PhaseClock::Skipping() = next >= 2;
            const double until = RealSeconds() + 60.0;
            while (panel.StateOf(next) != ButtonState::Done && RealSeconds() < until) co_await NextFrame();
            PhaseClock::Skipping() = false;
            if (Music::TrackLive()) co_await Music::StopTrack(0.15f);
        }
        const double until = RealSeconds() + 10.0;
        while (panel.LeversLocked() && RealSeconds() < until) co_await NextFrame();
        m_busy = false;
        Say(panel.LeversLocked() ? "SE TRABO, REVISAR" : "PALANCAS LISTAS");
    }

    Co RunScript() {
        for (const std::string& step : m_script) {
            if (step == "init") {
                co_await Init();
            } else if (step == "meltdown") {
                Crisis(CrisisCommand::Meltdown, "DERRETIMIENTO FORZADO");
                co_await WaitUntil([] { return Music::TrackLive() && Music::TrackTime() >= 0.0; });
            } else if (step.rfind("skip:", 0) == 0) {
                co_await NextFrame();
                SkipTo(std::atof(step.c_str() + 5));
            } else if (step.rfind("wait:", 0) == 0) {
                co_await WaitSeconds(static_cast<float>(std::atof(step.c_str() + 5)));
            } else if (step == "freeze") {
                Crisis(CrisisCommand::Freeze, "CONGELAMIENTO FORZADO");
            } else if (step == "shutdown") {
                Crisis(CrisisCommand::Shutdown, "APAGADO FORZADO");
            } else if (step == "detonation") {
                Crisis(CrisisCommand::Detonation, "DETONACION FORZADA");
            } else if (step == "purge") {
                Crisis(CrisisCommand::Purge, "PURGA FALLIDA");
            } else {
                Log::Warn(L"[dev] paso desconocido en AN0NALY_DEV: " + Utf8ToWide(step));
            }
            co_await NextFrame();
        }
        Log::Info(L"[dev] guion automatico terminado");
    }

    std::vector<std::string> m_script;
    bool m_busy = false;
    bool m_enabled = true;
};

STRACE_REGISTER_SCRIPT(DevShortcuts)

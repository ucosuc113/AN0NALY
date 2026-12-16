// Las pruebas de R6-d: el derretimiento, sus finales y lo que los muestra.
//
// POR QUE CASI TODO ES DOMINIO
//
// Un derretimiento de verdad son 200 segundos de pista, y cada final termina
// la partida: correr uno en la suite se llevaria por delante las fases 2 y 3 de
// todas las demas pruebas (es la misma razon por la que R6bCheck no aprieta la
// purga). Asi que las REGLAS - en que acto se esta, cada cuanto se arranca una
// pieza, que pide el aborto en cada acto, cuando suena la sirena, que se traga
// el agujero y cuando, que final da - estan en `Core/Meltdown` sin motor, y aqui
// se recorren los 200 segundos con un `for`.
//
// En vivo se prueba lo que la coreografia USA y no se puede probar sin frame: la
// alarma de la sala (que devuelve las luces al soltarla), el tinte del escudo,
// el destello de pantalla. Todo en los primeros segundos de partida, que es la
// unica ventana en la que nadie mas toca las luces
// (ver R6Check; esta va justo despues de la suya), y devolviendo todo como estaba.

#include "Core/Endings.h"
#include "Core/Meltdown.h"
#include "Data/MeltdownTuning.h"
#include "Services/GameWorld.h"
#include "Services/Lighting.h"
#include "Services/RestoreScreen.h"
#include "Services/ScreenFlash.h"
#include "Services/Settings.h"
#include "Services/Shield.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"
#include "Engine/Text.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace strace;
using namespace anomaly;
using namespace anomaly::meltdown;

namespace {

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[r6d] OK   " : L"[r6d] FALLA ") + what + L"  -  " + detail);
}

std::wstring Num(double v) { return std::to_wstring(v); }
std::wstring Num(int v) { return std::to_wstring(v); }
std::wstring W(const std::string& s) { return Utf8ToWide(s); }

AbortInputs Ready() {
    AbortInputs in;
    in.coolant = 100.0f;
    in.fanRpm = 3000.0f;
    in.operationalEmitters = 7;
    in.latPower = 100.0f;
    in.diaPower = 100.0f;
    return in;
}

void TimelineChecks() {
    // 1. Los actos cambian donde dice el original.
    Check(L"los actos: I hasta 58 s, II hasta 128 s, III despues",
          ActAt(0) == 1 && ActAt(57.9) == 1 && ActAt(58.0) == 2 && ActAt(127.9) == 2 && ActAt(128.0) == 3,
          W(ActName(1)) + L" / " + W(ActName(2)) + L" / " + W(ActName(3)));

    // 2. Recorrer la pista entera como lo hace el director, contando lo que
    //    pasa. Es la prueba de que las cadencias suman lo que tienen que sumar.
    constexpr double kDt = 1.0 / 60.0;
    int tears = 0, waves = 0, burns = 0;
    double firstTear = -1.0, firstWave = -1.0;
    float tearT = 0.0f, burnT = 0.0f;
    int waveBar = -1;
    for (double t = 0.0; t < kNoReturn; t += kDt) {
        if (t >= kWavesFrom) {
            const int bar = static_cast<int>(t / kBar);
            if (bar != waveBar && bar % WaveEveryBars(t) == 0) {
                waveBar = bar;
                ++waves;
                if (firstWave < 0) firstWave = t;
            }
        }
        if (t >= kTearFrom && t < kNoReturn - 2.0) {
            tearT -= static_cast<float>(kDt);
            if (tearT <= 0.0f) {
                tearT = TearEvery(t, false);
                ++tears;
                if (firstTear < 0) firstTear = t;
            }
        }
        if (t >= kRouteFrom && t < kNoReturn - 2.0) {
            burnT -= static_cast<float>(kDt);
            if (burnT <= 0.0f) {
                burnT = BurnEvery(t, false);
                ++burns;
            }
        }
    }
    Check(L"la primera pieza se arranca a los 34 s, la primera onda a los 52",
          std::fabs(firstTear - kTearFrom) < 0.05 && firstWave >= kWavesFrom && firstWave < kWavesFrom + kBar * 3,
          L"pieza " + Num(firstTear) + L" s, onda " + Num(firstWave) + L" s");
    // 2 en el acto I (cada 15 s desde el 34), 7 en el II (cada 10) y 8 en el
    // III (cada 5,5): 17. Si una cadencia se rompe (cero, negativa) esto se va
    // a miles; si se pierde un acto, a la mitad.
    Check(L"el derretimiento arranca unas diecisiete piezas y quema unos reles", tears >= 15 && tears <= 20 &&
                                                                                       burns >= 15 && burns <= 35,
          Num(tears) + L" piezas, " + Num(burns) + L" reles, " + Num(waves) + L" ondas");
    Check(L"el violento va al doble de rapido", std::fabs(TearEvery(10, true) - TearEvery(10, false) * 0.5f) < 1e-4f,
          Num(TearEvery(10, true)) + L" s contra " + Num(TearEvery(10, false)));
    Check(L"la ventana de rescate se achica hasta el bloqueo",
          std::fabs(TearWindow(kTearFrom) - 3.4f) < 1e-3f && std::fabs(TearWindow(kLockout) - 1.5f) < 1e-3f &&
              TearWindow(100) < TearWindow(50),
          Num(TearWindow(kTearFrom)) + L" -> " + Num(TearWindow(kLockout)) + L" s");
}

void AbortChecks() {
    AbortInputs in = Ready();
    Check(L"en el acto I alcanza con refrigerar", AbortGate(30.0, in).empty(), L"'" + W(AbortGate(30.0, in)) + L"'");
    in.coolant = 40.0f;
    Check(L"sin refrigerante no se frena, y se dice cuanto falta", AbortGate(30.0, in) == "COOLANT 40/70",
          W(AbortGate(30.0, in)));
    in = Ready();
    in.operationalEmitters = 2;
    Check(L"en el acto II hacen falta tres emisores disparando",
          AbortGate(30.0, in).empty() && AbortGate(70.0, in) == "NEED 3 FIRING EMITTERS (2)", W(AbortGate(70.0, in)));
    in = Ready();
    in.latPower = 600.0f;
    in.diaPower = 300.0f;
    Check(L"en el acto III ademas hay que bajar la potencia de los laseres",
          AbortGate(100.0, in).empty() && AbortGate(130.0, in) == "LASER POWER 900/700", W(AbortGate(130.0, in)));
    in = Ready();
    Check(L"pasado el bloqueo no hay vuelta atras, se haga lo que se haga", AbortGate(156.0, in) == "CONTAINMENT LOST",
          W(AbortGate(156.0, in)));
    in.violent = true;
    Check(L"el violento (purga fallida) no se puede frenar", AbortGate(60.0, in) == "COOLANT RESERVES EMPTY",
          W(AbortGate(60.0, in)));
    Check(L"un cerco fuera de cuadro manda sobre cualquier otra pista",
          Hint("COOLANT 40/70", false, 1, true, false) == "CLAMP FAILING - LOOK OUTSIDE" &&
              Hint("COOLANT 40/70", false, 0, true, false) == "COOLANT FLOW CUT - RIGHT MONITOR" &&
              Hint("COOLANT 40/70", true, 1, false, true) == "COOLANT 40/70",
          L"cerco > ruta cortada > lo que falta");
    Check(L"el reloj del cartel", Clock(175.0f) == "T-02:55" && Clock(0.2f) == "T-00:01" && Clock(-3.0f) == "T-00:00",
          W(Clock(175.0f)));
}

void SirenChecks() {
    int on = 0, off = 0;
    for (double t = 10.0; t < 150.0; t += 0.05) (SirenLevel(t) > -50.0f ? on : off)++;
    Check(L"la sirena suena a rafagas en el medio del derretimiento", on > 0 && off > on,
          Num(on) + L" muestras sonando, " + Num(off) + L" calladas");
    Check(L"y entra fuerte, y se queda puesta en el ultimo tramo",
          SirenLevel(2.0) == kSirenDb && SirenLevel(kNoReturn - 10.0) == kSirenDb + 2.0f,
          Num(SirenLevel(2.0)) + L" / " + Num(SirenLevel(kNoReturn - 10.0)) + L" dB");
}

void HungerScheduleChecks() {
    const auto& pre = PreDevour();
    const auto& climax = ClimaxHunger();
    bool sorted = std::is_sorted(climax.begin(), climax.end(), [](auto& a, auto& b) { return a.t < b.t; });
    bool inside = climax.front().t >= kClimaxT && climax.back().t < kFinalHit;
    Check(L"lo que el agujero se traga va en orden y entre el climax y el ultimo golpe",
          sorted && inside && pre.size() == 2 && climax.size() == 24,
          Num(static_cast<int>(climax.size())) + L" eventos de " + Num(climax.front().t) + L" a " +
              Num(climax.back().t) + L" s");
    double worst = 0.0;
    for (double now : {3.0, 41.7, 99.9, 160.2}) {
        const double shift = BarAlignedShift(now, kDetStart);
        worst = std::max(worst, std::fabs(std::fmod(shift, kBar)) > kBar / 2 ? kBar - std::fabs(std::fmod(shift, kBar))
                                                                               : std::fabs(std::fmod(shift, kBar)));
    }
    Check(L"el salto de reloj es siempre un numero entero de compases", worst < 1e-6, L"resto " + Num(worst));
    Check(L"cada derretimiento da su final", std::string(MeltdownEnding(false, false)) == "meltdown" &&
                                               std::string(MeltdownEnding(true, false)) == "failed_freeze" &&
                                               std::string(MeltdownEnding(false, true)) == "detonation",
          L"meltdown / failed_freeze / detonation");
}

void EndingsChecks() {
    Endings e;
    const bool first = e.Unlock("freeze");
    const bool again = e.Unlock("freeze");
    const bool bogus = e.Unlock("septimo_final");
    Check(L"un final se desbloquea una sola vez, y uno que no existe no se inventa",
          first && !again && !bogus && e.Count() == 1, Num(e.Count()) + L" de " + Num(Endings::kCount));
    e.Unlock("averted");
    Endings back;
    back.Deserialize(e.Serialize());
    Check(L"los finales se guardan y se leen igual",
          back.IsUnlocked("freeze") && back.IsUnlocked("averted") && back.Count() == 2, W(e.Serialize()));
    Endings old;
    old.Deserialize("[endings]\r\nfreeze=true\r\nclave_vieja=true\r\nmeltdown=1\r\n");
    Check(L"un archivo viejo o editado a mano se lee sin romperse",
          old.Count() == 2 && old.IsUnlocked("freeze") && old.IsUnlocked("meltdown"), Num(old.Count()));
}

} // namespace

class R6dCheck : public IScript {
public:
    void OnStart() override {
        // Lo que las pruebas escriban no puede ir a los archivos del jugador.
        GameWorld::SetEndingsSandbox(true);
        Settings::SetSandbox(true);
    }

    void OnUpdate(float delta) override {
        ++m_frames;
        m_gameT += delta;
        if (m_frames == 4) {
            TimelineChecks();
            AbortChecks();
            SirenChecks();
            HungerScheduleChecks();
            EndingsChecks();
        }
        // A los dos segundos y no antes: R6Check mide su tiron de luz en el
        // primer segundo, y la alarma reescribe esas mismas luces.
        if (!m_live && m_gameT >= 2.0f) StartLive();
        if (m_live && m_gameT >= m_liveT + 0.35f && !m_alarmMeasured) {
            m_alarmMeasured = true;
            // Latiendo: las luces van en rojo.
            Check(L"la alarma tine la sala de rojo y late", Lighting::AlarmOn() && Lighting::RoomLightTotal() > 0.0f,
                  L"suma " + Num(Lighting::RoomLightTotal()));
            Lighting::Alarm(false);
            Check(L"y al soltarla la sala queda al 75%, como despues de encenderla",
                  std::fabs(Lighting::RoomLightTotal() - Lighting::RoomLightFull() * 0.75f) < 0.01f,
                  Num(Lighting::RoomLightTotal()) + L" de " + Num(Lighting::RoomLightFull()));
            // Y la sala vuelve a como estaba antes de la prueba.
            Lighting::RestoreForTest(m_before);
            Check(L"el destello de pantalla se apaga solo", ScreenFlash::Alpha() < 0.01f, Num(ScreenFlash::Alpha()));
            const DirectX::XMFLOAT3 c = Shield::Color();
            Check(L"el escudo se tine", std::fabs(c.x - 1.0f) < 0.05f && c.y < 0.5f,
                  Num(c.x) + L", " + Num(c.y) + L", " + Num(c.z));
            Shield::TintTo({0.35f, 0.8f, 1.0f}, {0.7f, 0.95f, 1.0f}, 0.0f);
            Check(L"la pantalla de restablecimiento no aparece sola", !RestoreScreen::Visible(), L"escondida");
        }
    }

private:
    void StartLive() {
        m_live = true;
        m_liveT = m_gameT;
        m_before = Lighting::RoomLightTotal();
        Lighting::Alarm(true, 0.667f);
        ScreenFlash::Set({1.0f, 0.4f, 0.3f}, 0.5f);
        StartCoroutine(ScreenFlash::AlphaTo(0.0f, 0.2f), gameObject);
        Shield::TintTo({1.0f, 0.35f, 0.3f}, {1.0f, 0.75f, 0.6f}, 0.0f);
    }

    int m_frames = 0;
    float m_gameT = 0.0f;
    bool m_live = false;
    bool m_alarmMeasured = false;
    float m_liveT = 0.0f;
    float m_before = 0.0f;
};

AN0NALY_REGISTER_CHECK(R6dCheck)

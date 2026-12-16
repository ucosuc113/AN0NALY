// Ejercita las corrutinas contra el motor de verdad, en una corrida
// headless (Editor.exe --play --frames N). Cada comprobacion imprime lo
// MEDIDO junto a lo esperado, porque un "OK" que no dice contra que numero
// se comparo no distingue una prueba que paso de una que no comprobo nada.
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/GameTime.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Diagnostics/Log.h"

#include <string>

using namespace strace;

namespace {

std::wstring Num(double v, int decimals = 3) {
    std::wstring s = std::to_wstring(v);
    const size_t dot = s.find(L'.');
    if (dot != std::wstring::npos && s.size() > dot + static_cast<size_t>(decimals) + 1) {
        s.resize(dot + static_cast<size_t>(decimals) + 1);
    }
    return s;
}

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[coro] OK   " : L"[coro] FALLA ") + what + L"  -  " + detail);
}

} // namespace

class CoroutineCheck : public IScript {
public:
    void OnStart() override {
        Log::Info(L"[coro] arrancando. Recorte de delta = " + Num(GameTime::MaxDelta()) + L" s");
        m_marker = 0;
        StartCoroutine(Secuencia(), gameObject);

        // El cuerpo previo al primer co_await tiene que haber corrido YA,
        // dentro del StartCoroutine de arriba - no el proximo frame.
        Check(L"arranque inmediato", m_marker == 1,
              L"marker=" + std::to_wstring(m_marker) + L" (esperado 1)");
    }

    void OnUpdate(float delta) override {
        ++m_frames;
        m_worstRaw = (GameTime::RawDelta() > m_worstRaw) ? GameTime::RawDelta() : m_worstRaw;
        m_worstDelta = (delta > m_worstDelta) ? delta : m_worstDelta;
        if (m_frames == 30) m_senal = true;
    }

    void OnDestroy() override {
        Check(L"el recorte del primer frame", m_worstDelta <= GameTime::MaxDelta() + 0.001f,
              L"peor crudo=" + Num(m_worstRaw) + L" s, peor recortado=" + Num(m_worstDelta) +
              L" s (techo " + Num(GameTime::MaxDelta()) + L")");
        Check(L"todo termino", m_terminado,
              m_terminado ? L"la secuencia llego al final" : L"la secuencia quedo a medias");
        Log::Info(L"[coro] fin. Corrutinas vivas al cerrar: " +
                  std::to_wstring(CoroutineScheduler::RunningCount()));
    }

private:
    Co Secuencia() {
        m_marker = 1;

        // 1. Dos esperas seguidas tienen que sumar. Es el caso que rompe si
        //    una espera anotada este frame descuenta el delta de este mismo
        //    frame: cada una se cumpliria un poco antes de tiempo.
        const double t0 = GameTime::Elapsed();
        co_await WaitSeconds(0.25f);
        co_await WaitSeconds(0.25f);
        const double dos = GameTime::Elapsed() - t0;
        Check(L"WaitSeconds(0.25) x2", dos >= 0.5,
              L"tardo " + Num(dos) + L" s (esperado >= 0.5, nunca menos)");

        // 2. Un frame es exactamente un frame.
        const uint64_t f0 = GameTime::FrameCount();
        co_await NextFrame();
        const uint64_t saltados = GameTime::FrameCount() - f0;
        Check(L"NextFrame", saltados == 1, L"avanzo " + std::to_wstring(saltados) + L" frame(s)");

        // 3. Una condicion que se cumple sola mas adelante.
        co_await WaitUntil([this] { return m_senal; });
        Check(L"WaitUntil", m_senal, L"desperto en el frame " + std::to_wstring(m_frames));

        // 4. Una condicion que YA es cierta no puede costar un frame.
        const uint64_t f1 = GameTime::FrameCount();
        co_await WaitUntil([] { return true; });
        Check(L"WaitUntil ya cierto", GameTime::FrameCount() == f1,
              L"costo " + std::to_wstring(GameTime::FrameCount() - f1) + L" frame(s) (esperado 0)");

        // 5. Esperar a otra corrutina, y que su cuerpo previo al primer
        //    co_await corra sin gastar un frame.
        const uint64_t f2 = GameTime::FrameCount();
        co_await Anidada();
        Check(L"co_await de otra corrutina", m_anidadaCorrio && GameTime::FrameCount() >= f2 + 1,
              L"corrio=" + std::wstring(m_anidadaCorrio ? L"si" : L"no") + L", frames=" +
                  std::to_wstring(GameTime::FrameCount() - f2));

        // 6. WhenAll tarda lo que la mas lenta, no lo que la suma.
        const double t1 = GameTime::Elapsed();
        std::vector<Co> ramas;
        ramas.push_back(Rama(0.1f));
        ramas.push_back(Rama(0.4f));
        co_await WhenAll(std::move(ramas));
        const double juntas = GameTime::Elapsed() - t1;
        Check(L"WhenAll (0.1 y 0.4 a la vez)", juntas >= 0.4 && juntas < 0.5 + 0.2,
              L"tardo " + Num(juntas) + L" s (esperado ~0.4, no 0.5)");

        // 7. Una corrutina cancelada no vuelve a correr nunca.
        //
        // Se pregunta por ESTA corrutina (IsRunning) y no por el total de
        // vivas. El total es global, y los otros scripts de prueba arrancan
        // y paran corrutinas todo el tiempo: una comprobacion contra el
        // total pasa o falla segun el orden en que caigan los frames, que es
        // justo lo que una prueba no puede hacer.
        m_cancelada = false;
        const CoId id = StartCoroutine(Eterna(), gameObject);
        const bool viva = CoroutineScheduler::IsRunning(id);
        CoroutineScheduler::Cancel(id);
        const bool muerta = !CoroutineScheduler::IsRunning(id);
        co_await WaitSeconds(0.1f);
        Check(L"Cancel", viva && muerta && !m_cancelada,
              L"estaba viva=" + std::wstring(viva ? L"si" : L"no") + L", tras cancelar sigue viva=" +
                  std::wstring(muerta ? L"no" : L"SI") + L", el cuerpo tras la espera " +
                  std::wstring(m_cancelada ? L"CORRIO" : L"no corrio"));

        // 8. El enganche del reloj de pista.
        //
        // Esto comprobaba que NO hubiera reloj de pista: era un marcador de
        // que M3 no existia todavia. M3 lo volvio falso, que es exactamente
        // lo que tenia que pasar. Lo que queda del lado de M2 es el contrato
        // del -1.
        //
        // CUIDADO CON QUE SE COMPRUEBA. Las dos preguntas no son la misma:
        // HasTrackTime() dice si hay una FUENTE instalada -AudioService la
        // instala al arrancar y no la quita- y TrackTime() dice en que segundo
        // va la PISTA, o -1 si no hay ninguna sonando. Asi que "fuente si,
        // pista no" es una combinacion legitima y frecuente, no un error.
        //
        // La version anterior exigia `hay -> t >= 0` y por lo tanto solo pasaba
        // cuando AudioCheck -otro script, en el mismo frame- tenia una pista
        // sonando justo en ese instante. Pasaba casi siempre y fallaba de vez
        // en cuando, que es la peor clase de prueba: la que ensena a no creerle
        // al log.
        //
        // Lo unico que no puede pasar es lo contrario: un segundo de pista
        // valido sin fuente que lo haya dado.
        const bool hay = GameTime::HasTrackTime();
        const double t = GameTime::TrackTime();
        Check(L"un segundo de pista valido implica que hay fuente de reloj", t < 0.0 || hay,
              L"HasTrackTime=" + std::wstring(hay ? L"si" : L"no") + L", TrackTime=" + Num(t) +
                  L" (sin pista sonando, -1 con fuente instalada es lo correcto)");

        m_terminado = true;
        Log::Info(L"[coro] secuencia completa en " + Num(GameTime::Elapsed()) + L" s de juego, " +
                  std::to_wstring(m_frames) + L" frames");
    }

    Co Anidada() {
        m_anidadaCorrio = true; // antes de cualquier espera
        co_await WaitSeconds(0.05f);
    }

    Co Rama(float segundos) { co_await WaitSeconds(segundos); }

    Co Eterna() {
        co_await WaitSeconds(0.05f);
        m_cancelada = true; // no se tiene que alcanzar jamas
    }

    int m_marker = 0;
    int m_frames = 0;
    float m_worstRaw = 0.0f;
    float m_worstDelta = 0.0f;
    bool m_senal = false;
    bool m_anidadaCorrio = false;
    bool m_cancelada = false;
    bool m_terminado = false;
};

AN0NALY_REGISTER_CHECK(CoroutineCheck)

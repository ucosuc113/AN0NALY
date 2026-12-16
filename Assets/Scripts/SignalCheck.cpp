#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"
#include "Engine/Gameplay/Signal.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Gameplay/GameTime.h"
#include "Engine/Diagnostics/Log.h"

#include <memory>
#include <string>

using namespace strace;

namespace {

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[signal] OK   " : L"[signal] FALLA ") + what + L"  -  " + detail);
}

} // namespace

class SignalCheck : public IScript {
public:
    void OnStart() override {
        Basicas();
        StartCoroutine(Secuencia(), gameObject);
    }

    void OnDestroy() override {
        Check(L"todo termino", m_terminado,
              m_terminado ? L"la secuencia llego al final" : L"la secuencia quedo a medias");
    }

private:
    void Basicas() {
        // 1. Lo minimo: conectar, emitir, recibir el dato.
        {
            Signal<int> s;
            int visto = -1;
            auto c = s.Connect([&](int v) { visto = v; });
            s.Emit(7);
            Check(L"emitir y recibir", visto == 7 && s.ConnectionCount() == 1,
                  L"recibido=" + std::to_wstring(visto) + L", conexiones=" +
                      std::to_wstring(s.ConnectionCount()));
        }

        // 2. La conexion muere con su ScopedConnection, sin que nadie la
        //    desconecte a mano. Es lo que hace segura la suscripcion desde
        //    un script que puede desaparecer en cualquier momento.
        {
            Signal<> s;
            int veces = 0;
            {
                auto c = s.Connect([&] { ++veces; });
                s.Emit();
            }
            s.Emit(); // ya fuera del bloque: no tiene que contar
            Check(L"la conexion muere con su alcance", veces == 1 && s.ConnectionCount() == 0,
                  L"llamadas=" + std::to_wstring(veces) + L" (esperado 1), conexiones=" +
                      std::to_wstring(s.ConnectionCount()));
        }

        // 3. Si muere la SENAL primero, la conexion tiene que darse cuenta.
        //    Sin el testigo compartido, este destructor escribiria sobre
        //    memoria liberada - y lo haria en silencio casi siempre.
        {
            ScopedConnection sobreviviente;
            {
                auto s = std::make_unique<Signal<int>>();
                sobreviviente = s->Connect([](int) {});
                Check(L"conectada mientras la senal vive", sobreviviente.Connected(), L"Connected()=si");
            }
            Check(L"sobrevivir a la muerte de la senal", !sobreviviente.Connected(),
                  L"Connected()=" + std::wstring(sobreviviente.Connected() ? L"si" : L"no") + L" (esperado no)");
        }

        // 4. Desconectar desde dentro de un slot. Pasa de verdad: un aviso
        //    que se apaga solo la primera vez que salta.
        {
            Signal<> s;
            int a = 0, b = 0;
            ScopedConnection cb;
            auto ca = s.Connect([&] {
                ++a;
                cb.Disconnect(); // mata a b mientras se esta emitiendo
            });
            cb = s.Connect([&] { ++b; });
            s.Emit();
            Check(L"desconectar durante la emision", a == 1 && b == 0,
                  L"a=" + std::to_wstring(a) + L" (esperado 1), b=" + std::to_wstring(b) + L" (esperado 0)");
        }

        // 5. Conectar desde dentro de un slot: el nuevo NO recibe la
        //    emision que estaba en curso, solo las siguientes. Lo contrario
        //    seria un bucle infinito en cuanto alguien se reconecte.
        {
            Signal<> s;
            int nuevos = 0;
            ScopedConnection tardia;
            auto c = s.Connect([&] {
                if (!tardia.Connected()) tardia = s.Connect([&] { ++nuevos; });
            });
            s.Emit();
            const int trasPrimera = nuevos;
            s.Emit();
            Check(L"conectar durante la emision", trasPrimera == 0 && nuevos == 1,
                  L"tras la 1a=" + std::to_wstring(trasPrimera) + L" (esperado 0), tras la 2a=" +
                      std::to_wstring(nuevos) + L" (esperado 1)");
        }

        // 6. Varios argumentos.
        {
            Signal<int, float> s;
            int i = 0;
            float f = 0.0f;
            auto c = s.Connect([&](int a, float b) { i = a; f = b; });
            s.Emit(3, 1.5f);
            Check(L"senal de dos datos", i == 3 && f == 1.5f,
                  L"(" + std::to_wstring(i) + L", " + std::to_wstring(f) + L")");
        }
    }

    Co Secuencia() {
        // 7. co_await sobre una senal de un dato devuelve el dato pelado.
        StartCoroutine(EmitirEn(0.15f), gameObject);
        const uint64_t f0 = GameTime::FrameCount();
        const int fase = co_await m_faseEmpezada;
        Check(L"co_await de una senal", fase == 42 && GameTime::FrameCount() > f0,
              L"recibido=" + std::to_wstring(fase) + L" (esperado 42) tras " +
                  std::to_wstring(GameTime::FrameCount() - f0) + L" frames");

        // 8. Al despertar, el slot temporal tiene que haberse ido: si no,
        //    cada espera dejaria un suscriptor muerto pegado a la senal.
        Check(L"la espera no deja suscriptores", m_faseEmpezada.ConnectionCount() == 0,
              L"conexiones=" + std::to_wstring(m_faseEmpezada.ConnectionCount()));

        // 9. Cancelar una corrutina que esta esperando una senal tampoco
        //    puede dejar el slot puesto.
        const CoId esperando = StartCoroutine(EsperarParaSiempre(), gameObject);
        co_await NextFrame();
        const int mientrasEspera = m_nuncaSeEmite.ConnectionCount();
        CoroutineScheduler::Cancel(esperando);
        Check(L"cancelar mientras espera una senal",
              mientrasEspera == 1 && m_nuncaSeEmite.ConnectionCount() == 0,
              L"mientras esperaba=" + std::to_wstring(mientrasEspera) + L", tras cancelar=" +
                  std::to_wstring(m_nuncaSeEmite.ConnectionCount()));

        m_terminado = true;
        Log::Info(L"[signal] secuencia completa");
    }

    Co EmitirEn(float segundos) {
        co_await WaitSeconds(segundos);
        m_faseEmpezada.Emit(42);
    }

    Co EsperarParaSiempre() {
        co_await m_nuncaSeEmite;
        Log::Error(L"[signal] esto no se tendria que imprimir nunca");
    }

    Signal<int> m_faseEmpezada;
    Signal<> m_nuncaSeEmite;
    bool m_terminado = false;
};

AN0NALY_REGISTER_CHECK(SignalCheck)

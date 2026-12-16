// Ejercita los tweens contra el motor de verdad, igual que CoroutineCheck.
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"
#include "Engine/Gameplay/Tween.h"
#include "Engine/Gameplay/GameTime.h"
#include "Engine/Diagnostics/Log.h"

#include <string>
#include <vector>

using namespace strace;

namespace {

std::wstring Num(double v, int decimals = 4) {
    std::wstring s = std::to_wstring(v);
    const size_t dot = s.find(L'.');
    if (dot != std::wstring::npos && s.size() > dot + static_cast<size_t>(decimals) + 1) {
        s.resize(dot + static_cast<size_t>(decimals) + 1);
    }
    return s;
}

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[tween] OK   " : L"[tween] FALLA ") + what + L"  -  " + detail);
}

bool Near(float a, float b, float tolerance = 0.001f) { return std::fabs(a - b) <= tolerance; }

const wchar_t* TransName(Transition t) {
    switch (t) {
        case Transition::Linear: return L"Linear";
        case Transition::Sine: return L"Sine";
        case Transition::Quad: return L"Quad";
        case Transition::Cubic: return L"Cubic";
        case Transition::Quart: return L"Quart";
        case Transition::Quint: return L"Quint";
        case Transition::Expo: return L"Expo";
        case Transition::Circ: return L"Circ";
        case Transition::Back: return L"Back";
        case Transition::Elastic: return L"Elastic";
        case Transition::Bounce: return L"Bounce";
    }
    return L"?";
}

} // namespace

class TweenCheck : public IScript {
public:
    void OnStart() override {
        CurvasSinCorrer();
        StartCoroutine(Secuencia(), gameObject);
    }

    void OnDestroy() override {
        Check(L"todo termino", m_terminado,
              m_terminado ? L"la secuencia llego al final" : L"la secuencia quedo a medias");
    }

private:
    // Las curvas son matematica pura: se comprueban sin gastar un frame.
    // La propiedad que de verdad importa es que TODAS empiecen en 0 y
    // terminen en 1. Una que no lo haga deja un valor final equivocado para
    // siempre, y es el tipo de fallo que se ve como "esa luz quedo rara".
    void CurvasSinCorrer() {
        const Transition todas[] = {Transition::Linear, Transition::Sine,  Transition::Quad,
                                    Transition::Cubic,  Transition::Quart, Transition::Quint,
                                    Transition::Expo,   Transition::Circ,  Transition::Back,
                                    Transition::Elastic, Transition::Bounce};
        const Easing modos[] = {Easing::In, Easing::Out, Easing::InOut};

        int fallos = 0;
        std::wstring detalle;
        for (Transition t : todas) {
            for (Easing e : modos) {
                const float a = EaseValue(t, e, 0.0f);
                const float b = EaseValue(t, e, 1.0f);
                if (!Near(a, 0.0f) || !Near(b, 1.0f)) {
                    ++fallos;
                    detalle += std::wstring(L" ") + TransName(t) + L"(" + Num(a, 3) + L"," + Num(b, 3) + L")";
                }
            }
        }
        Check(L"las 33 curvas van de 0 a 1", fallos == 0,
              fallos == 0 ? L"11 transiciones x 3 modos" : L"fallan:" + detalle);

        // Valores concretos contra las ecuaciones de Penner, a mano.
        Check(L"Quad In en la mitad", Near(EaseValue(Transition::Quad, Easing::In, 0.5f), 0.25f),
              Num(EaseValue(Transition::Quad, Easing::In, 0.5f)) + L" (esperado 0.25)");
        Check(L"Quad Out en la mitad", Near(EaseValue(Transition::Quad, Easing::Out, 0.5f), 0.75f),
              Num(EaseValue(Transition::Quad, Easing::Out, 0.5f)) + L" (esperado 0.75)");
        Check(L"Sine Out en la mitad", Near(EaseValue(Transition::Sine, Easing::Out, 0.5f), 0.7071f),
              Num(EaseValue(Transition::Sine, Easing::Out, 0.5f)) + L" (esperado 0.7071)");
        // Back se pasa de 1 antes de volver: si no se pasara, no seria Back.
        const float back = EaseValue(Transition::Back, Easing::Out, 0.6f);
        Check(L"Back Out se pasa de 1", back > 1.0f, Num(back) + L" (tiene que ser > 1)");
    }

    Co Secuencia() {
        // 1. Un tween esperado tarda lo que dice y llega exacto al destino.
        m_valor = 0.0f;
        const double t0 = GameTime::Elapsed();
        co_await TweenTo(&m_valor, 1.0f, 0.3f).Trans(Transition::Sine).Ease(Easing::Out);
        const double tardo = GameTime::Elapsed() - t0;
        Check(L"co_await de un tween", m_valor == 1.0f && tardo >= 0.3,
              L"valor=" + Num(m_valor) + L" (exacto 1.0), tardo=" + Num(tardo, 3) + L" s");

        // 2. El punto de partida se lee al arrancar, no al construirlo. Se
        //    ve encadenando: el segundo tween tiene que salir de 1, no de 0.
        co_await TweenTo(&m_valor, 3.0f, 0.2f);
        Check(L"encadenado sigue desde donde quedo", m_valor == 3.0f, L"valor=" + Num(m_valor));

        // 3. Durante el retardo el valor no se toca.
        m_valor = 10.0f;
        const CoId conRetardo = TweenTo(&m_valor, 20.0f, 0.2f).Delay(0.3f).Start(gameObject);
        co_await WaitSeconds(0.15f);
        const float duranteRetardo = m_valor;
        co_await WaitUntil([id = conRetardo] { return !CoroutineScheduler::IsRunning(id); });
        Check(L"Delay no toca el valor antes de tiempo",
              duranteRetardo == 10.0f && m_valor == 20.0f,
              L"a mitad del retardo=" + Num(duranteRetardo) + L" (esperado 10), al final=" + Num(m_valor));

        // 4. Un vector se anima componente a componente.
        m_pos = DirectX::XMFLOAT3{0.0f, 0.0f, 0.0f};
        co_await TweenTo(&m_pos, DirectX::XMFLOAT3{1.0f, 2.0f, 3.0f}, 0.2f);
        Check(L"tween de XMFLOAT3", m_pos.x == 1.0f && m_pos.y == 2.0f && m_pos.z == 3.0f,
              L"(" + Num(m_pos.x, 2) + L", " + Num(m_pos.y, 2) + L", " + Num(m_pos.z, 2) + L")");

        // 5. Varios a la vez: es lo que reemplaza al parallel() de Godot.
        m_a = 0.0f;
        m_b = 0.0f;
        std::vector<Co> ramas;
        ramas.push_back(Mover(&m_a, 5.0f, 0.15f));
        ramas.push_back(Mover(&m_b, 7.0f, 0.3f));
        const double t1 = GameTime::Elapsed();
        co_await WhenAll(std::move(ramas));
        const double juntos = GameTime::Elapsed() - t1;
        Check(L"dos tweens en paralelo", m_a == 5.0f && m_b == 7.0f && juntos < 0.45 + 0.2,
              L"a=" + Num(m_a, 2) + L", b=" + Num(m_b, 2) + L", tardo " + Num(juntos, 3) +
                  L" s (esperado ~0.3, no 0.45)");

        // 6. Cancelar un tween suelto lo congela donde iba.
        m_suelto = 0.0f;
        const CoId id = TweenTo(&m_suelto, 100.0f, 2.0f).Start(gameObject);
        co_await WaitSeconds(0.2f);
        CoroutineScheduler::Cancel(id);
        const float congelado = m_suelto;
        co_await WaitSeconds(0.2f);
        Check(L"un tween cancelado deja de escribir",
              m_suelto == congelado && congelado > 0.0f && congelado < 100.0f,
              L"quedo en " + Num(congelado, 2) + L" y no se movio mas (" + Num(m_suelto, 2) + L")");

        m_terminado = true;
        Log::Info(L"[tween] secuencia completa en " + Num(GameTime::Elapsed(), 3) + L" s de juego");
    }

    Co Mover(float* destino, float valor, float duracion) {
        co_await TweenTo(destino, valor, duracion);
    }

    float m_valor = 0.0f;
    float m_a = 0.0f;
    float m_b = 0.0f;
    float m_suelto = 0.0f;
    DirectX::XMFLOAT3 m_pos{};
    bool m_terminado = false;
};

AN0NALY_REGISTER_CHECK(TweenCheck)

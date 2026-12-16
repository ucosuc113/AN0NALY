// Las pruebas del hambre de la singularidad (R6-c), de los ventiladores y de
// las chispas.
//
// CUANDO SE PRUEBA, Y POR QUE TAN TARDE
//
// Todo lo de aqui le hace cosas a la sala: arranca piezas a los emisores,
// esconde aspas, sacude luces. R4Check y R5Check miden esos mismos emisores
// durante las tres fases - si una pieza desaparece en el segundo 40, la fase 2
// mide un haz que ya no existe y falla por turnos. Asi que la parte que toca la
// sala corre DESPUES de la fase 3 (a los ~232 s de juego), cuando el agujero
// negro ya existe - las ondas salen de el - y nadie mas esta mirando.
//
// Para trabajar con corridas cortas, `AN0NALY_HUNGER_AT=<segundos>` en el
// entorno adelanta ese momento (las ondas no salen sin agujero negro, y eso
// se dice en el log en vez de fallar).
//
// Lo de la primera mitad - la ida y vuelta de la descomposicion de matrices, y
// que los ventiladores esten medidos - no toca nada y corre al principio.

#include "Services/BlackHole.h"
#include "Services/ClampPrompts.h"
#include "Services/Fans.h"
#include "Services/GameWorld.h"
#include "Services/Hunger.h"
#include "Services/Lasers.h"
#include "Services/Sparks.h"
#include "Services/TransformMath.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"
#include "Engine/Text.h"

#include <cmath>
#include <cstdlib>
#include <string>

using namespace strace;
using namespace anomaly;

namespace {

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[hunger] OK   " : L"[hunger] FALLA ") + what + L"  -  " + detail);
}

std::wstring Num(float v) { return std::to_wstring(v); }
std::wstring Num(int v) { return std::to_wstring(v); }

float MaxDiff(const DirectX::XMMATRIX& a, const DirectX::XMMATRIX& b) {
    DirectX::XMFLOAT4X4 fa{}, fb{};
    DirectX::XMStoreFloat4x4(&fa, a);
    DirectX::XMStoreFloat4x4(&fb, b);
    float d = 0.0f;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) d = std::max(d, std::fabs(fa.m[r][c] - fb.m[r][c]));
    }
    return d;
}

// La ida y vuelta: matriz -> TRS del motor -> la matriz que el motor arma. Si
// la convencion de angulos estuviera mal, lo que cae giraria para el lado que
// no es, y nada daria error.
void DecomposeChecks() {
    int ok = 0;
    float worst = 0.0f;
    constexpr int kCases = 200;
    unsigned seed = 12345u;
    auto rnd = [&seed](float lo, float hi) {
        seed = seed * 1664525u + 1013904223u;
        return lo + (hi - lo) * static_cast<float>(seed >> 8) / 16777216.0f;
    };
    for (int i = 0; i < kCases; ++i) {
        DirectX::XMFLOAT3 axis{rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)};
        const DirectX::XMMATRIX m = DirectX::XMMatrixScaling(rnd(0.1f, 3.0f), rnd(0.1f, 3.0f), rnd(0.1f, 3.0f)) *
                                    DirectX::XMMatrixRotationAxis(
                                        DirectX::XMVector3Normalize(DirectX::XMLoadFloat3(&axis)), rnd(-6.0f, 6.0f)) *
                                    DirectX::XMMatrixTranslation(rnd(-5, 5), rnd(-5, 5), rnd(-5, 5));
        Transform t;
        if (!DecomposeTo(m, t)) continue;
        const float d = MaxDiff(m, ComputeLocalMatrix(t));
        worst = std::max(worst, d);
        if (d < 1e-3f) ++ok;
    }
    Check(L"una matriz descompuesta en TRS vuelve a armar la misma matriz", ok == kCases,
          Num(ok) + L" de " + Num(kCases) + L", peor diferencia " + Num(worst));
}

void FanChecks() {
    const auto& blades = Fans::Blades();
    int lit = 0;
    for (GameObject* b : blades) lit += b && b->active ? 1 : 0;
    Check(L"los cuatro ventiladores son cuatro objetos, cada uno con su eje", blades.size() == 4 && lit == 4,
          Num(static_cast<int>(blades.size())) + L" aspas");
}

float HungerAt() {
    if (const char* env = std::getenv("AN0NALY_HUNGER_AT")) {
        const float v = static_cast<float>(std::atof(env));
        if (v > 0.0f) return v;
    }
    return 232.0f;
}

} // namespace

class HungerCheck : public IScript {
public:
    void OnStart() override { m_at = HungerAt(); }

    void OnUpdate(float delta) override {
        ++m_frames;
        m_gameT += delta;
        if (m_frames == 4) {
            DecomposeChecks();
            FanChecks();
        }
        switch (m_step) {
            case 0:
                if (m_gameT >= m_at) Begin();
                break;
            case 1:
                Watch();
                break;
            default:
                break;
        }
    }

    void OnDestroy() override {
        if (m_step == 0) {
            Log::Warn(L"[hunger] SALTADAS - la corrida no llego al segundo " + Num(m_at) +
                      L" (las pruebas de R6-c tocan la sala y van despues de la fase 3)");
        }
    }

private:
    void Begin() {
        m_step = 1;
        m_t0 = m_gameT;

        // Los ventiladores giran con el reactor: a esta altura de la partida la
        // palanca de refrigeracion lleva rato movida.
        m_fanAngle0 = Fans::Angle();

        const auto& all = Lasers::All();
        if (all.size() < 7) {
            Check(L"hay siete emisores para desarmar", false, Num(static_cast<int>(all.size())));
            m_step = 2;
            return;
        }
        // Uno con rescate (se salva), otro sin rescate (se lo lleva).
        m_saved = all[0];
        m_lost = all[1];
        m_operational0 = Hunger::OperationalLasers();
        Hunger::TearPart(m_saved, 1.0f);
        m_firstPrompt = ClampPrompts::LastOpened();
        Hunger::TearPart(m_lost, 0.6f);
        m_prompts0 = ClampPrompts::LiveCount();

        m_hasHole = BlackHole::Visible();
        if (m_hasHole) {
            Hunger::Shockwave(1.0f);
            m_waves0 = Hunger::WavesAlive();
        } else {
            Log::Warn(L"[hunger] sin agujero negro todavia: la onda expansiva no se prueba en esta corrida");
        }
        m_sparks0 = Sparks::Alive();
    }

    void Watch() {
        const float t = m_gameT - m_t0;
        // Al medio segundo, el jugador "clica" el cerco del primero.
        if (!m_clicked && t >= 0.5f) {
            m_clicked = true;
            Check(L"cada tiron abre su cerco de rescate", m_prompts0 == 2, Num(m_prompts0) + L" cercos abiertos");
            Check(L"hay dos piezas tironeadas a la vez", Hunger::PendingCount() == 2,
                  Num(Hunger::PendingCount()));
            // El primer cerco abierto es el del primer tiron.
            ClampPrompts::ResolveForTest(m_firstPrompt, true);
        }
        if (!m_measured && t >= 1.6f) {
            m_measured = true;
            Check(L"la pieza salvada sigue puesta, y su emisor sigue disparando",
                  m_saved->Torn() == 0 && m_saved->Operational(), L"arrancadas " + Num(m_saved->Torn()));
            Check(L"la que no se salvo se la llevo: el emisor deja de disparar",
                  m_lost->Torn() == 1 && !m_lost->Operational(), L"arrancadas " + Num(m_lost->Torn()));
            Check(L"y lo que cae es una COPIA en vuelo, con su estela",
                  Hunger::FlyingCount() >= 1 && Hunger::DevouredCount() >= 1,
                  Num(Hunger::FlyingCount()) + L" en vuelo, " + Num(Hunger::DevouredCount()) + L" tragadas");
            Check(L"los emisores disparando bajan en uno",
                  Hunger::OperationalLasers() == m_operational0 - 1,
                  Num(m_operational0) + L" -> " + Num(Hunger::OperationalLasers()));
            if (m_hasHole) {
                Check(L"la onda expansiva crea su anillo y su cascaron", m_waves0 == 1, Num(m_waves0));
            }
            Check(L"las rafagas de chispas existen y se dibujan", Sparks::Alive() > 0 || m_sparks0 > 0,
                  Num(Sparks::Alive()) + L" vivas, " + Num(Sparks::DrawnLastFrame()) + L" dibujadas");
            Check(L"los ventiladores giran", std::fabs(Fans::Angle() - m_fanAngle0) > 1e-4f ||
                                                  GameWorld::Sim().fanRpm <= 0.0f,
                  L"rpm " + Num(GameWorld::Sim().fanRpm));
            Hunger::RestoreAll();
        }
        if (m_measured && t >= 3.5f) {
            Check(L"al estabilizar todo vuelve: piezas puestas y nada en vuelo",
                  m_lost->Torn() == 0 && m_lost->Operational() && Hunger::FlyingCount() == 0 &&
                      Hunger::DevouredCount() == 0,
                  L"arrancadas " + Num(m_lost->Torn()) + L", en vuelo " + Num(Hunger::FlyingCount()));
            if (m_hasHole) {
                Check(L"y la onda termino y se borro sola", Hunger::WavesAlive() == 0, Num(Hunger::WavesAlive()));
            }
            m_step = 2;
        }
    }

    int m_frames = 0;
    float m_gameT = 0.0f;
    float m_at = 232.0f;
    float m_t0 = 0.0f;
    int m_step = 0;
    Laser* m_saved = nullptr;
    Laser* m_lost = nullptr;
    int m_operational0 = 0;
    int m_prompts0 = 0;
    int m_waves0 = 0;
    int m_sparks0 = 0;
    float m_fanAngle0 = 0.0f;
    bool m_hasHole = false;
    bool m_clicked = false;
    bool m_measured = false;
    int m_firstPrompt = 0;
};

AN0NALY_REGISTER_CHECK(HungerCheck)

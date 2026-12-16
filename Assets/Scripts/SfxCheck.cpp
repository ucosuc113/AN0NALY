// Las pruebas del sintetizador de efectos (G1).
//
// Un sonido no se puede OIR desde un .cpp, pero casi todo lo que puede salir
// mal en un sintetizador se puede medir: una muestra NaN (un filtro que se
// inestabiliza revienta el mezclador entero, no solo ese sonido), un pico que
// no es el pedido (un efecto que satura o que no se oye), un bucle con costura
// (la sirena haciendo clic cada 2,4 s durante tres minutos), un sonido con la
// duracion equivocada (la cola de la reverb que no se agrego).
//
// La primera mitad es de datos a datos y no necesita ni frame ni dispositivo:
// vive aqui solo porque el juego todavia no tiene un binario de pruebas propio.
// La segunda mira que el servicio de verdad termine de sintetizar en la partida
// y que lo que se pide suene - contado, no oido.

#include "Services/Sfx.h"
#include "Synth/SfxSynth.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"
#include "Engine/Text.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

using namespace strace;
using namespace anomaly;

namespace {

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[sfx] OK   " : L"[sfx] FALLA ") + what + L"  -  " + detail);
}

std::wstring Num(float v) { return std::to_wstring(v); }
std::wstring Num(int v) { return std::to_wstring(v); }
std::wstring Num(size_t v) { return std::to_wstring(v); }

float Peak(const std::vector<float>& s) {
    float m = 0.0f;
    for (float v : s) m = std::max(m, std::fabs(v));
    return m;
}

bool Finite(const std::vector<float>& s) {
    for (float v : s) {
        if (!std::isfinite(v)) return false;
    }
    return true;
}

float Seconds(const std::vector<float>& s) { return static_cast<float>(s.size()) / synth::kSampleRate; }

void BankChecks() {
    const auto t0 = std::chrono::steady_clock::now();
    synth::Bank ui = synth::BuildUi();
    synth::Bank room = synth::BuildRoom();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    Log::Info(L"[sfx] sintesis del banco entero, en el hilo del juego: " + std::to_wstring(static_cast<int>(ms)) +
              L" ms (en partida va en otro hilo)");

    // 1. Estan todos los del original, y ninguno de mas.
    {
        size_t missing = 0;
        std::wstring which;
        for (const auto& n : synth::UiNames()) {
            if (!ui.count(n)) {
                ++missing;
                which += Utf8ToWide(n) + L" ";
            }
        }
        for (const auto& n : synth::RoomNames()) {
            if (!room.count(n)) {
                ++missing;
                which += Utf8ToWide(n) + L" ";
            }
        }
        const size_t total = ui.size() + room.size();
        Check(L"estan los 40 efectos del original (13 de CRT y menu, 27 de la sala)",
              missing == 0 && ui.size() == 13 && room.size() == 27,
              Num(total) + L" generados" + (missing ? L"; faltan: " + which : L""));
    }

    // 2. Ni una muestra NaN o infinita. Un biquad mal ajustado diverge, y en el
    //    mezclador un NaN contamina la suma de TODAS las voces del frame.
    {
        int bad = 0;
        std::wstring which;
        for (const synth::Bank* bank : {&ui, &room}) {
            for (const auto& [name, variants] : *bank) {
                for (const auto& v : variants) {
                    if (!Finite(v.samples) || v.samples.empty()) {
                        ++bad;
                        which += Utf8ToWide(name) + L" ";
                    }
                }
            }
        }
        Check(L"ninguna muestra NaN, infinita, ni un sonido vacio", bad == 0,
              bad == 0 ? L"los 40" : which);
    }

    // 3. El pico es el que pidio el original (`_wav(..., peak)`): normalizado,
    //    no recortado. Uno que pase de 1 recorta; uno muy por debajo no se oye.
    {
        struct Want {
            const char* name;
            float peak;
        };
        const Want wants[] = {{"crt_click", 0.55f}, {"menu_appear", 0.3f}, {"explosion", 0.95f},
                              {"siren", 0.35f},     {"lever_tick", 0.35f}, {"cryo_freeze", 0.55f}};
        int ok = 0;
        std::wstring detail;
        for (const Want& w : wants) {
            const synth::Bank& bank = ui.count(w.name) ? ui : room;
            const float p = Peak(bank.at(w.name).front().samples);
            if (std::fabs(p - w.peak) < 0.01f) ++ok;
            detail += Utf8ToWide(w.name) + L"=" + Num(p) + L" ";
        }
        Check(L"cada efecto sale normalizado a su pico (sin recorte)", ok == 6, detail);
    }

    // 4. Las cinco variantes de la tecla del CRT son DISTINTAS: es su razon de
    //    ser (una tecla repetida suena a metralleta).
    {
        const auto& types = ui.at("crt_type");
        int distinct = 0;
        for (size_t i = 1; i < types.size(); ++i) {
            if (types[i].samples != types[0].samples) ++distinct;
        }
        Check(L"las cinco teclas del CRT son cinco sonidos distintos", types.size() == 5 && distinct == 4,
              Num(types.size()) + L" variantes, " + Num(distinct) + L" distintas de la primera");
    }

    // 5. Los BUCLES empalman: el salto entre la ultima muestra y la primera no
    //    es mayor que el salto tipico entre dos muestras seguidas. Una costura
    //    es un clic por vuelta: en la sirena, uno cada 2,4 s durante tres
    //    minutos de derretimiento.
    {
        int ok = 0;
        std::wstring detail;
        for (const char* name : {"siren", "fluoro_hum", "plasma_hum"}) {
            const auto& s = room.at(name).front().samples;
            float maxStep = 0.0f;
            for (size_t i = 1; i < s.size(); ++i) maxStep = std::max(maxStep, std::fabs(s[i] - s[i - 1]));
            const float seam = std::fabs(s.front() - s.back());
            const bool loops = room.at(name).front().loop;
            if (loops && seam <= maxStep * 1.05f) ++ok;
            detail += Utf8ToWide(name) + L": costura " + Num(seam) + L" / paso max " + Num(maxStep) + L"; ";
        }
        Check(L"los tres bucles (sirena y zumbidos) empalman sin clic", ok == 3, detail);
    }

    // 6. Las duraciones: el cuerpo mas la cola de reverb o de eco, que es la
    //    parte que mas facil se pierde al portar (`out.resize(n + tail)`).
    {
        struct Want {
            const char* name;
            float seconds;
        };
        // explosion: 6 + 3 de cola; laser_lock: 1 + 1,6; menu_click: 0,35 + 0,9.
        const Want wants[] = {{"explosion", 9.0f}, {"laser_lock", 2.6f}, {"menu_click", 1.25f},
                              {"implosion", 0.5f}};
        int ok = 0;
        std::wstring detail;
        for (const Want& w : wants) {
            const synth::Bank& bank = ui.count(w.name) ? ui : room;
            const float s = Seconds(bank.at(w.name).front().samples);
            if (std::fabs(s - w.seconds) < 0.01f) ++ok;
            detail += Utf8ToWide(w.name) + L"=" + Num(s) + L" s ";
        }
        Check(L"las duraciones incluyen la cola de reverb y de eco", ok == 4, detail);
    }

    // 7. El mismo banco dos veces es el mismo banco: las semillas son fijas.
    {
        synth::Bank again = synth::BuildUi();
        Check(L"la sintesis es reproducible (semillas fijas)",
              again.at("crt_power_on").front().samples == ui.at("crt_power_on").front().samples,
              L"crt_power_on dos veces");
    }

    // 8. El tono: el doble de rapido es la mitad de largo.
    {
        const auto& s = room.at("spark").front().samples;
        const auto up = synth::Resample(s, 2.0f);
        const auto down = synth::Resample(s, 0.5f);
        Check(L"cambiar el tono cambia la duracion en proporcion",
              up.size() == s.size() / 2 && (down.size() == s.size() * 2 || down.size() == s.size() * 2 - 1),
              Num(s.size()) + L" -> x2 " + Num(up.size()) + L", x0,5 " + Num(down.size()));
    }
}

} // namespace

class SfxCheck : public IScript {
public:
    void OnUpdate(float delta) override {
        ++m_frames;
        m_gameT += delta;
        if (m_frames == 3) BankChecks();

        // El servicio de la partida. Tiene que terminar en un tiempo razonable:
        // con el banco a medias, los primeros sonidos de la fase 1 (los emisores
        // saliendo de la pared, a los ~8 s) se descartarian por tarde.
        if (!m_readyChecked && (Sfx::AllReady() || m_gameT > 20.0f)) {
            m_readyChecked = true;
            Check(L"el banco de la partida esta entero antes de que la fase 1 lo necesite", Sfx::AllReady(),
                  Sfx::AllReady() ? L"listo a los " + Num(m_gameT) + L" s de juego"
                                  : L"a los 20 s todavia no");
            m_before = Sfx::PlayedCount();
            Sfx::Play("crt_ok", -40.0f);
            Sfx::Play("no_existe_de_ninguna_manera");
            m_probeFrame = m_frames;
        }
        if (m_probeFrame > 0 && m_frames == m_probeFrame + 2) {
            m_probeFrame = -1;
            // ">= 1" y no "== 1": en esos dos frames el JUEGO tambien puede sonar
            // efectos. Con el banco listo desde el primer frame (en web se
            // sintetiza sin hilo, ver Sfx.cpp) la prueba cae justo en la intro y
            // contaba 4. Lo que importa es que el pedido sono y el que no existe
            // no.
            Check(L"un sonido pedido suena, y uno que no existe se descarta avisando",
                  Sfx::PlayedCount() >= m_before + 1 && Sfx::DroppedCount() >= 1,
                  Num(Sfx::PlayedCount() - m_before) + L" sonado, " + Num(Sfx::DroppedCount()) + L" descartado");
        }
    }

    void OnDestroy() override {
        // Contado al final: cuantos efectos sono la partida entera, y si alguno
        // se perdio por llegar antes que el sintetizador. No es una comprobacion
        // (depende de cuanto dure la corrida), es un dato para mirar.
        Log::Info(L"[sfx] la partida sono " + Num(Sfx::PlayedCount()) + L" efectos; descartados: " +
                  Num(Sfx::DroppedCount()) + L" (uno es el de la prueba, a proposito)");
    }

private:
    int m_frames = 0;
    float m_gameT = 0.0f;
    bool m_readyChecked = false;
    int m_before = 0;
    int m_probeFrame = 0;
};

AN0NALY_REGISTER_CHECK(SfxCheck)

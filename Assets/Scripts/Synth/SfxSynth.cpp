#include "SfxSynth.h"

// Linea por linea con `sfx_synth.gd`: cada funcion lleva el comentario del
// original y el mismo orden de capas, para que comparar los dos archivos sea
// leerlos uno al lado del otro. Lo unico que cambia es el idioma.
//
// Una trampa del idioma, y por eso hay variables de mas: en GDScript
// `a(rng.x()) + b(rng.x())` evalua de izquierda a derecha; en C++ el orden de
// dos llamadas dentro de la misma expresion NO esta definido. Con un solo
// generador compartido eso cambiaria el ruido segun el compilador. Por eso cada
// llamada al generador va en su propia sentencia.

#include <algorithm>
#include <cmath>

namespace anomaly::synth {

namespace {

constexpr float kTau = 6.28318530717958647692f;
constexpr float kPi = 3.14159265358979323846f;
constexpr float kSr = static_cast<float>(kSampleRate);

// PCG32 (O'Neill), sembrado como el `RandomNumberGenerator` de Godot. No da
// los mismos numeros que Godot - ver la cabecera - pero da los mismos cada vez.
class Rng {
public:
    explicit Rng(uint64_t seed) {
        m_inc = (1442695040888963407ULL << 1u) | 1u;
        m_state = 0;
        Next();
        m_state += seed;
        Next();
    }
    uint32_t Next() {
        const uint64_t old = m_state;
        m_state = old * 6364136223846793005ULL + m_inc;
        const uint32_t xorshifted = static_cast<uint32_t>(((old >> 18u) ^ old) >> 27u);
        const uint32_t rot = static_cast<uint32_t>(old >> 59u);
        return (xorshifted >> rot) | (xorshifted << ((~rot + 1u) & 31u));
    }
    // [0, 1)
    float Randf() { return static_cast<float>(Next() >> 8) * (1.0f / 16777216.0f); }
    float Range(float from, float to) { return from + Randf() * (to - from); }

private:
    uint64_t m_state = 0;
    uint64_t m_inc = 0;
};

int Len(float seconds) { return static_cast<int>(seconds * kSr); }

float Lerp(float a, float b, float t) { return a + (b - a) * t; }

float Smoothstep(float e0, float e1, float x) {
    if (e0 == e1) return x < e0 ? 0.0f : 1.0f;
    const float s = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return s * s * (3.0f - 2.0f * s);
}

// Envolvente ataque lineal + caida exponencial.
float Ad(float t, float attack, float decay) {
    if (t < 0.0f) return 0.0f;
    if (t < attack) return t / attack;
    return std::exp(-(t - attack) / decay);
}

// Onda casi cuadrada: tanh de un seno. k alto = mas cuadrada y aspera.
float SoftSquare(float phase, float k) { return std::tanh(k * std::sin(phase)) / std::tanh(k); }

// Filtro de un polo: Lp() pasa bajos, Hp() pasa altos.
struct OnePole {
    float a = 0.0f;
    float y = 0.0f;
    explicit OnePole(float cutoff) : a(1.0f - std::exp(-kTau * cutoff / kSr)) {}
    float Lp(float x) {
        y += a * (x - y);
        return y;
    }
    float Hp(float x) { return x - Lp(x); }
};

// Biquad (RBJ). Solo pasa banda, que es lo que se usa.
struct Biquad {
    float b0 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;

    static Biquad Bandpass(float freq, float q) {
        Biquad f;
        f.SetBandpass(freq, q);
        return f;
    }
    void SetBandpass(float freq, float q) {
        const float w0 = kTau * freq / kSr;
        const float alpha = std::sin(w0) / (2.0f * q);
        const float a0 = 1.0f + alpha;
        b0 = alpha / a0;
        b2 = -alpha / a0;
        a1 = -2.0f * std::cos(w0) / a0;
        a2 = (1.0f - alpha) / a0;
    }
    float Process(float x) {
        const float y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        return y;
    }
};

using Buf = std::vector<float>;

// Eco con realimentacion; la cola se agrega al final del buffer.
Buf Echo(const Buf& dry, float delayS, float feedback, float tailS) {
    const size_t d = static_cast<size_t>(delayS * kSr);
    Buf out = dry;
    out.resize(dry.size() + static_cast<size_t>(tailS * kSr), 0.0f);
    OnePole lp(2500.0f);
    for (size_t i = d; i < out.size(); ++i) out[i] += lp.Lp(out[i - d]) * feedback;
    return out;
}

// Reverb tipo Schroeder/Freeverb (4 peines con amortiguacion + 2 pasa-todo).
// roomScale alarga los retardos (espacio mas grande), feedback alarga la
// cola, damp la oscurece. La cola se agrega al final del buffer.
Buf Reverb(const Buf& dry, float wet, float roomScale, float feedback, float damp, float tailS) {
    const size_t n = dry.size() + static_cast<size_t>(tailS * kSr);
    Buf input = dry;
    input.resize(n, 0.0f);
    auto sized = [roomScale](int base) {
        return Buf(static_cast<size_t>(std::max(1, static_cast<int>(base * roomScale))), 0.0f);
    };
    Buf c0 = sized(1557), c1 = sized(1617), c2 = sized(1491), c3 = sized(1422);
    Buf a0 = sized(556), a1 = sized(441);
    float l0 = 0.0f, l1 = 0.0f, l2 = 0.0f, l3 = 0.0f;
    const float inv = 1.0f - damp;
    Buf out(n, 0.0f);
    for (size_t k = 0; k < n; ++k) {
        const float x = input[k] * 0.25f;
        float& s0 = c0[k % c0.size()];
        float& s1 = c1[k % c1.size()];
        float& s2 = c2[k % c2.size()];
        float& s3 = c3[k % c3.size()];
        const float y0 = s0, y1 = s1, y2 = s2, y3 = s3;
        l0 = y0 * inv + l0 * damp;
        l1 = y1 * inv + l1 * damp;
        l2 = y2 * inv + l2 * damp;
        l3 = y3 * inv + l3 * damp;
        s0 = x + l0 * feedback;
        s1 = x + l1 * feedback;
        s2 = x + l2 * feedback;
        s3 = x + l3 * feedback;
        float acc = y0 + y1 + y2 + y3;
        float& p0 = a0[k % a0.size()];
        const float b0 = p0;
        p0 = acc + b0 * 0.5f;
        acc = b0 - acc;
        float& p1 = a1[k % a1.size()];
        const float b1 = p1;
        p1 = acc + b1 * 0.5f;
        acc = b1 - acc;
        out[k] = input[k] + acc * wet;
    }
    return out;
}

// Normaliza al pico pedido y suaviza bordes (sin clics). En bucle: sin
// fundidos en los bordes. El original empaqueta ademas a 16 bits; aqui el
// motor recibe float directamente, asi que ese paso sobra.
Sound Finish(Buf samples, float peak, bool loop = false) {
    const size_t n = samples.size();
    // Bordes primero: entrada de 8 muestras (0,2 ms, no se come el transiente
    // de los clics) y salida de 5 ms. Despues se normaliza lo que queda.
    if (!loop && n > 0) {
        const size_t fade = std::min(static_cast<size_t>(0.005f * kSr), n / 4);
        for (size_t i = 0; i < std::min<size_t>(8, n); ++i) samples[i] *= static_cast<float>(i) / 8.0f;
        if (fade > 0) {
            for (size_t i = n - fade; i < n; ++i) samples[i] *= static_cast<float>(n - 1 - i) / fade;
        }
    }
    float m = 0.0f;
    for (float v : samples) m = std::max(m, std::fabs(v));
    const float gain = peak / std::max(m, 0.000001f);
    for (float& v : samples) v = std::clamp(v * gain, -1.0f, 1.0f);
    return Sound{std::move(samples), loop};
}

// --- CRT -------------------------------------------------------------------

// Clic de rele seco + bip casi cuadrado corto.
Buf CrtClick(Rng& rng) {
    Buf s(Len(0.11f));
    OnePole hp(1500.0f), lp(5000.0f);
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float noise = rng.Range(-1.0f, 1.0f);
        const float relay = hp.Hp(noise) * std::exp(-t / 0.0015f) * 0.9f;
        const float body = std::sin(kTau * 2300.0f * t) * std::exp(-t / 0.006f) * 0.4f;
        const float bt = t - 0.004f;
        float beep = 0.0f;
        if (bt >= 0.0f) {
            ph += kTau * 1175.0f / kSr;
            beep = SoftSquare(ph, 3.0f) * Ad(bt, 0.002f, 0.035f) * 0.5f;
        }
        s[i] = relay + body + lp.Lp(beep);
    }
    return s;
}

// Tic minimo para el hover sobre la terminal.
Buf CrtHover() {
    Buf s(Len(0.035f));
    OnePole lp(4000.0f);
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        ph += kTau * 1568.0f / kSr;
        s[i] = lp.Lp(SoftSquare(ph, 2.5f) * Ad(t, 0.001f, 0.008f));
    }
    return s;
}

// Tecla/impresora: rafaga de ruido en banda con un clic. Cada llamada sale
// distinta (tono de la banda y clic al azar).
Buf CrtType(Rng& rng) {
    Buf s(Len(0.03f));
    const float band = rng.Range(2500.0f, 4200.0f);
    Biquad bp = Biquad::Bandpass(band, 1.2f);
    const float clickF = rng.Range(1500.0f, 2100.0f);
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float r = rng.Range(-1.0f, 1.0f);
        const float noise = bp.Process(r) * std::exp(-t / 0.003f) * 1.6f;
        const float click = std::sin(kTau * clickF * t) * std::exp(-t / 0.002f) * 0.5f;
        s[i] = noise + click;
    }
    return s;
}

// "OK": dos bips cortos ascendentes.
Buf CrtOk() {
    Buf s(Len(0.09f));
    OnePole lp(5000.0f);
    float ph1 = 0.0f, ph2 = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        ph1 += kTau * 1760.0f / kSr;
        ph2 += kTau * 2349.0f / kSr;
        const float a = SoftSquare(ph1, 2.5f) * Ad(t, 0.001f, 0.015f);
        float b = 0.0f;
        if (t >= 0.032f) b = SoftSquare(ph2, 2.5f) * Ad(t - 0.032f, 0.001f, 0.02f);
        s[i] = lp.Lp(a + b);
    }
    return s;
}

// Encendido: golpe grave del tubo, chisporroteo de estatica, zumbido de red
// que sube y el pitido agudo del flyback (15,7 kHz) muy bajo.
Buf CrtPowerOn(Rng& rng) {
    Buf s(Len(1.4f));
    OnePole crackleHp(2000.0f);
    Biquad hissBp = Biquad::Bandpass(5000.0f, 0.7f);
    float thunkPh = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        // Golpe: seno que cae de 70 a 38 Hz, saturado suave.
        thunkPh += kTau * Lerp(70.0f, 38.0f, std::min(t / 0.2f, 1.0f)) / kSr;
        const float thunk = std::tanh(1.5f * std::sin(thunkPh)) * Ad(t, 0.003f, 0.09f) * 0.9f;
        // Chisporroteo: impulsos sueltos, cada vez mas raros.
        const float p = 0.05f * std::exp(-t / 0.12f);
        float imp = 0.0f;
        if (rng.Randf() < p) imp = rng.Range(-1.0f, 1.0f);
        const float crackle = crackleHp.Hp(imp) * 0.35f * std::exp(-t / 0.35f);
        // Zumbido de red: sube en 0,3 s y queda bajo.
        const float humEnv = Smoothstep(0.0f, 0.3f, t) * Lerp(1.0f, 0.15f, Smoothstep(0.3f, 1.4f, t));
        const float hum = (std::sin(kTau * 60.0f * t) + 0.5f * std::sin(kTau * 120.0f * t)) * humEnv * 0.12f;
        // Siseo de carga estatica.
        const float hissEnv = Smoothstep(0.0f, 0.15f, t) * std::exp(-std::max(t - 0.15f, 0.0f) / 0.5f);
        const float r = rng.Range(-1.0f, 1.0f);
        const float hiss = hissBp.Process(r) * hissEnv * 0.15f;
        // Flyback.
        const float whine = std::sin(kTau * 15734.0f * t) * Smoothstep(0.1f, 0.3f, t) * 0.02f;
        s[i] = thunk + crackle + hum + hiss + whine;
    }
    return s;
}

// Apagado: chasquido electrico y barrido descendente (la imagen colapsando a
// un punto), con cola de estatica.
Buf CrtPowerOff(Rng& rng) {
    Buf s(Len(0.6f));
    OnePole sweepLp(3000.0f), tailLp(3000.0f);
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float r1 = rng.Range(-1.0f, 1.0f);
        const float snap = r1 * std::exp(-t / 0.002f) + std::sin(kTau * 180.0f * t) * std::exp(-t / 0.02f);
        // 900 -> 60 Hz exponencial en 0,35 s.
        const float f = 900.0f * std::pow(60.0f / 900.0f, std::min(t / 0.35f, 1.0f));
        ph += kTau * f / kSr;
        const float sweep = sweepLp.Lp(SoftSquare(ph, 2.0f)) * std::exp(-t / 0.18f) * 0.35f;
        const float r2 = rng.Range(-1.0f, 1.0f);
        const float tail = tailLp.Lp(r2) * std::exp(-t / 0.12f) * 0.12f;
        const float whine = std::sin(kTau * 15734.0f * t) * std::exp(-t / 0.03f) * 0.02f;
        s[i] = snap * 0.8f + sweep + tail + whine;
    }
    return s;
}

// --- Menu flotante ---------------------------------------------------------

// Clic suave y "espacial": seno con armonicos que cae un poco de tono, y eco
// que se oscurece en cada repeticion.
Buf MenuClick(Rng& rng) {
    Buf s(Len(0.35f));
    OnePole lp(2000.0f);
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float f = 587.0f * (1.0f - 0.06f * (1.0f - std::exp(-t / 0.05f)));
        ph += kTau * f / kSr;
        const float tone = std::sin(ph) + 0.35f * std::sin(ph * 1.5f) + 0.15f * std::sin(ph * 2.0f);
        const float r = rng.Range(-1.0f, 1.0f);
        const float transient = lp.Lp(r) * std::exp(-t / 0.004f) * 0.15f;
        s[i] = tone * Ad(t, 0.004f, 0.18f) + transient;
    }
    return Echo(s, 0.11f, 0.38f, 0.9f);
}

// Hover del menu: un roce muy suave hacia arriba.
Buf MenuHover() {
    Buf s(Len(0.15f));
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float f = Lerp(880.0f, 932.0f, std::min(t / 0.04f, 1.0f));
        ph += kTau * f / kSr;
        s[i] = (std::sin(ph) + 0.2f * std::sin(ph * 2.0f)) * Ad(t, 0.003f, 0.035f);
    }
    return Echo(s, 0.09f, 0.3f, 0.35f);
}

// Aparicion del menu: acorde que se abre con destellos, acompanando al logo que
// se materializa (~1,4 s).
Buf MenuAppear(Rng& rng) {
    Buf s(Len(2.4f));
    const float freqs[] = {220.0f, 330.0f, 440.0f, 554.37f, 659.25f, 880.0f};
    float rates[6], offs[6];
    for (int k = 0; k < 6; ++k) {
        rates[k] = rng.Range(2.0f, 5.0f);
        offs[k] = rng.Randf() * kTau;
    }
    Biquad bp = Biquad::Bandpass(800.0f, 1.5f);
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        float chord = 0.0f;
        for (int k = 0; k < 6; ++k) {
            // Cada nota con su propio temblor lento: brillo que "respira".
            const float trem = 0.6f + 0.4f * std::sin(kTau * rates[k] * t + offs[k]);
            chord += std::sin(kTau * freqs[k] * t) * trem / (1.0f + k * 0.4f);
        }
        const float env = Smoothstep(0.0f, 0.8f, t) * std::exp(-std::max(t - 0.8f, 0.0f) / 0.6f);
        // Ruido en banda que barre de 800 a 3000 Hz (el "polvo" del dithering).
        if (i % 64 == 0) bp.SetBandpass(Lerp(800.0f, 3000.0f, std::min(t / 1.4f, 1.0f)), 1.5f);
        const float r = rng.Range(-1.0f, 1.0f);
        const float air =
            bp.Process(r) * Smoothstep(0.0f, 0.5f, t) * std::exp(-std::max(t - 0.5f, 0.0f) / 0.5f) * 0.5f;
        s[i] = chord * env * 0.35f + air;
    }
    return s;
}

// Pausa: dos notas que bajan (congelar) o suben (reanudar), con un soplo
// filtrado que se cierra/abre. Mismo timbre que menu_click.
Buf PauseSweep(Rng& rng, bool down) {
    Buf s(Len(0.4f));
    const float n0 = down ? 659.25f : 440.0f;
    const float n1 = down ? 440.0f : 659.25f;
    Biquad bp = Biquad::Bandpass(1500.0f, 1.2f);
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const bool second = t >= 0.07f;
        ph += kTau * (second ? n1 : n0) / kSr;
        const float tone = std::sin(ph) + 0.3f * std::sin(ph * 1.5f) + 0.12f * std::sin(ph * 2.0f);
        const float env = !second ? Ad(t, 0.003f, 0.05f) * 0.8f : Ad(t - 0.07f, 0.003f, 0.16f);
        if (i % 64 == 0) {
            const float k = std::min(t / 0.3f, 1.0f);
            bp.SetBandpass(down ? Lerp(2600.0f, 600.0f, k) : Lerp(600.0f, 2600.0f, k), 1.2f);
        }
        const float r = rng.Range(-1.0f, 1.0f);
        const float air = bp.Process(r) * Ad(t, 0.02f, 0.12f) * 0.35f;
        s[i] = tone * env * 0.8f + air;
    }
    return Echo(s, 0.1f, 0.32f, 0.5f);
}

// Transicion de vista: soplo filtrado que barre (baja al tapar, sube al
// destapar) con una rafaga de bips cortos, uno por "fila" de cuadros.
Buf ViewShift(Rng& rng, bool closing) {
    Buf s(Len(0.5f));
    Biquad bp = Biquad::Bandpass(1500.0f, 1.4f);
    const float tickEvery = 0.034f;
    float tickF = 0.0f, tickPh = 0.0f;
    int lastIdx = -1;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        if (i % 64 == 0) {
            const float k = std::min(t / 0.42f, 1.0f);
            bp.SetBandpass(closing ? Lerp(3200.0f, 700.0f, k) : Lerp(700.0f, 3200.0f, k), 1.4f);
        }
        const float env = Smoothstep(0.0f, 0.14f, t) * std::exp(-std::max(t - 0.14f, 0.0f) / 0.14f);
        const float r = rng.Range(-1.0f, 1.0f);
        const float air = bp.Process(r) * env * 0.8f;

        // Bips: 12 en ~0,4 s, cada uno a su tono, cada vez mas suaves.
        const int idx = static_cast<int>(t / tickEvery);
        const float lt = t - idx * tickEvery;
        if (idx != lastIdx) {
            lastIdx = idx;
            const float base = rng.Range(1400.0f, 2200.0f);
            tickF = base * (closing ? 1.0f - 0.02f * idx : 1.0f + 0.02f * idx);
        }
        tickPh += kTau * tickF / kSr;
        float tick = 0.0f;
        if (idx < 12) tick = SoftSquare(tickPh, 2.0f) * std::exp(-lt / 0.006f) * 0.16f * (1.0f - idx / 13.0f);
        s[i] = air + tick;
    }
    return Echo(s, 0.08f, 0.25f, 0.3f);
}

// --- Sala ------------------------------------------------------------------

// Boton del panel: golpe seco de plastico con un "clac" metalico corto.
Buf PanelButton(Rng& rng) {
    Buf s(Len(0.3f));
    Biquad bp = Biquad::Bandpass(2400.0f, 3.0f);
    OnePole lp(900.0f);
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float noise = rng.Range(-1.0f, 1.0f);
        // Cuerpo: tono grave que cae rapido.
        ph += kTau * Lerp(180.0f, 90.0f, std::min(t / 0.05f, 1.0f)) / kSr;
        const float body = std::sin(ph) * Ad(t, 0.001f, 0.04f);
        const float thud = lp.Lp(noise) * Ad(t, 0.001f, 0.02f) * 1.2f;
        // Clac: segundo impacto corto (el boton tocando fondo).
        const float click = bp.Process(noise) * Ad(t - 0.012f, 0.0005f, 0.008f) * 1.5f;
        s[i] = body * 0.8f + thud + click;
    }
    return Reverb(s, 0.18f, 0.6f, 0.6f, 0.5f, 0.3f);
}

// Muesca de la palanca: tic metalico corto y agudo.
Buf LeverTick(Rng& rng) {
    Buf s(Len(0.08f));
    Biquad bp = Biquad::Bandpass(3800.0f, 4.0f);
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float r = rng.Range(-1.0f, 1.0f);
        const float click = bp.Process(r) * Ad(t, 0.0003f, 0.006f);
        const float ring = std::sin(kTau * 2900.0f * t) * Ad(t, 0.0005f, 0.012f) * 0.3f;
        s[i] = click * 1.6f + ring;
    }
    return Reverb(s, 0.12f, 0.4f, 0.5f, 0.5f, 0.15f);
}

// Palanca encajando: golpe metalico mas grave con un rebote corto.
Buf LeverClack(Rng& rng) {
    Buf s(Len(0.25f));
    Biquad bp = Biquad::Bandpass(1600.0f, 2.5f);
    OnePole lp(700.0f);
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float noise = rng.Range(-1.0f, 1.0f);
        const float hit = bp.Process(noise) * (Ad(t, 0.0005f, 0.012f) + 0.4f * Ad(t - 0.045f, 0.0005f, 0.008f));
        const float body = lp.Lp(noise) * Ad(t, 0.001f, 0.025f);
        const float ring = std::sin(kTau * 1250.0f * t) * Ad(t, 0.001f, 0.05f) * 0.2f;
        s[i] = hit * 1.4f + body + ring;
    }
    return Reverb(s, 0.16f, 0.5f, 0.55f, 0.5f, 0.25f);
}

// Tapa que se desliza: roce filtrado que acelera y frena, con un golpe suave al
// soltarse y otro al llegar al fondo.
Buf CoverSlide(Rng& rng) {
    Buf s(Len(1.2f));
    Biquad bp = Biquad::Bandpass(700.0f, 1.2f);
    OnePole lp(500.0f);
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float noise = rng.Range(-1.0f, 1.0f);
        // Roce: la velocidad sigue la curva del deslizamiento (0,13 .. 0,9 s).
        const float k = std::clamp((t - 0.13f) / 0.77f, 0.0f, 1.0f);
        const float speed = std::sin(k * kPi);
        if (i % 64 == 0) bp.SetBandpass(500.0f + 900.0f * speed, 1.2f);
        float rub = bp.Process(noise) * speed * 0.5f;
        // Traqueteo fino de las guias.
        rub *= 0.75f + 0.25f * std::sin(kTau * 38.0f * t);
        const float low = lp.Lp(noise);
        const float release = low * Ad(t - 0.02f, 0.002f, 0.03f) * 1.2f;
        const float stop = low * Ad(t - 0.9f, 0.002f, 0.05f) * 1.4f;
        s[i] = rub + release + stop;
    }
    return Reverb(s, 0.2f, 0.7f, 0.6f, 0.5f, 0.4f);
}

// Laser saliendo: motor hidraulico que acelera y frena (sigue la curva del
// recorrido, ~2,1 s), con siseo de presion y el traqueteo de los servos.
Buf LaserRise(Rng& rng) {
    Buf s(Len(2.5f));
    Biquad bp = Biquad::Bandpass(900.0f, 0.8f);
    OnePole lp(1200.0f);
    float ph = 0.0f, ph2 = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float k = std::clamp(t / 2.1f, 0.0f, 1.0f);
        // Velocidad de un recorrido cubico ease-in-out: campana.
        const float speed = 6.0f * k * (1.0f - k) / 1.5f;
        const float f = 70.0f + 120.0f * speed;
        ph += kTau * f / kSr;
        ph2 += kTau * f * 2.01f / kSr;
        float motor = SoftSquare(ph, 3.0f) * 0.5f + std::sin(ph2) * 0.3f;
        motor = lp.Lp(motor) * (0.25f + 0.75f * speed);
        if (i % 64 == 0) bp.SetBandpass(600.0f + 1800.0f * speed, 0.8f);
        const float r1 = rng.Range(-1.0f, 1.0f);
        const float hiss = bp.Process(r1) * (0.15f + 0.5f * speed);
        // Servos: tics rapidos que siguen la velocidad.
        float chatter = 0.5f + 0.5f * std::sin(kTau * (18.0f + 30.0f * speed) * t);
        const float r2 = rng.Range(-1.0f, 1.0f);
        chatter = std::pow(chatter, 12.0f) * r2 * 0.25f * speed;
        const float env = Smoothstep(0.0f, 0.15f, t) * (1.0f - Smoothstep(2.1f, 2.45f, t));
        s[i] = (motor + hiss + chatter) * env;
    }
    return Reverb(s, 0.35f, 1.2f, 0.8f, 0.4f, 1.2f);
}

// Laser asentandose: golpe metalico pesado con escape de presion.
Buf LaserLock(Rng& rng) {
    Buf s(Len(1.0f));
    OnePole lp(600.0f);
    Biquad bp = Biquad::Bandpass(3000.0f, 1.0f);
    const float metal[4][2] = {{211.0f, 0.5f}, {347.0f, 0.35f}, {589.0f, 0.25f}, {911.0f, 0.15f}};
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float noise = rng.Range(-1.0f, 1.0f);
        ph += kTau * Lerp(90.0f, 45.0f, std::min(t / 0.12f, 1.0f)) / kSr;
        const float thump = std::tanh(2.0f * std::sin(ph)) * Ad(t, 0.002f, 0.18f);
        const float hit = lp.Lp(noise) * std::exp(-t / 0.025f) * 2.5f;
        float clang = 0.0f;
        for (const auto& m : metal) clang += std::sin(kTau * m[0] * t) * std::exp(-t / m[1]) * 0.1f;
        const float vent = bp.Process(noise) * Ad(t - 0.08f, 0.03f, 0.25f) * 0.35f;
        s[i] = thump * 0.8f + hit * 0.5f + clang * Ad(t, 0.002f, 10.0f) + vent;
    }
    return Reverb(s, 0.45f, 1.35f, 0.85f, 0.35f, 1.6f);
}

// Ignicion del plasma: carga que sube de tono con chispazos y cierra con un
// golpe grave cuando el nucleo se llena (~1,5 s).
Buf PlasmaIgnite(Rng& rng) {
    Buf s(Len(2.6f));
    Biquad bp = Biquad::Bandpass(2000.0f, 2.0f);
    float ph = 0.0f, phSub = 0.0f, crackle = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float k = std::clamp(t / 1.5f, 0.0f, 1.0f);
        const float f = 180.0f * std::pow(10.0f, k);
        ph += kTau * f / kSr;
        const float whine = (std::sin(ph) + 0.3f * std::sin(ph * 2.0f)) * Smoothstep(0.0f, 0.3f, t) *
                            (1.0f - Smoothstep(1.45f, 1.6f, t)) * (0.3f + 0.4f * k);
        // Chispazos: impulsos al azar, cada vez mas seguidos.
        if (rng.Randf() < (0.0008f + 0.004f * k) && t < 1.5f) crackle = rng.Range(0.6f, 1.0f);
        crackle *= 0.985f;
        const float r1 = rng.Range(-1.0f, 1.0f);
        const float spark = bp.Process(r1) * crackle * 0.8f;
        // Golpe final: el plasma se estabiliza.
        phSub += kTau * Lerp(80.0f, 50.0f, std::clamp((t - 1.5f) / 0.4f, 0.0f, 1.0f)) / kSr;
        const float whoomp = std::sin(phSub) * Ad(t - 1.5f, 0.02f, 0.45f) * 1.2f;
        const float r2 = rng.Range(-1.0f, 1.0f);
        const float air = bp.Process(r2) * Ad(t - 1.5f, 0.01f, 0.3f) * 0.4f;
        s[i] = whine + spark + whoomp + air;
    }
    return Reverb(s, 0.35f, 1.1f, 0.8f, 0.4f, 1.0f);
}

// Zumbido del plasma en bucle (2 s: todas las frecuencias con ciclos enteros,
// el bucle no tiene costura).
Buf PlasmaHum(Rng& rng) {
    Buf s(Len(2.0f));
    Biquad bp = Biquad::Bandpass(1400.0f, 1.5f);
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float wobble = 1.0f + 0.15f * std::sin(kTau * 1.5f * t);
        const float tone = std::sin(kTau * 82.0f * t) * 0.6f + std::sin(kTau * 164.0f * t) * 0.3f +
                           std::sin(kTau * 246.0f * t) * 0.15f * wobble + std::sin(kTau * 493.0f * t) * 0.05f;
        const float r = rng.Range(-1.0f, 1.0f);
        const float fizz = bp.Process(r) * 0.08f * (0.7f + 0.3f * std::sin(kTau * 3.0f * t));
        s[i] = tone * wobble * 0.8f + fizz;
    }
    return s;
}

// Golpe de interruptor lejano (fila de luces del exterior): impacto grave en una
// sala enorme y un zumbido electrico que se apaga.
Buf FloodOn(Rng& rng) {
    Buf s(Len(1.4f));
    OnePole lp(500.0f);
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        ph += kTau * Lerp(70.0f, 40.0f, std::min(t / 0.2f, 1.0f)) / kSr;
        const float thump = std::tanh(2.2f * std::sin(ph)) * Ad(t, 0.002f, 0.22f);
        const float r = rng.Range(-1.0f, 1.0f);
        const float hit = lp.Lp(r) * std::exp(-t / 0.02f) * 2.0f;
        const float buzz = SoftSquare(kTau * 100.0f * t, 2.0f) * Ad(t - 0.03f, 0.02f, 0.35f) * 0.18f;
        s[i] = thump * 0.7f + hit * 0.4f + buzz;
    }
    return Reverb(s, 0.55f, 1.6f, 0.88f, 0.3f, 2.0f);
}

// Portal encendiendose: grave que crece con un acorde brillante encima.
Buf PortalOn(Rng& rng) {
    Buf s(Len(2.6f));
    const float freqs[] = {110.0f, 164.8f, 220.0f, 329.6f, 440.0f};
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float env = Smoothstep(0.0f, 1.0f, t) * std::exp(-std::max(t - 1.1f, 0.0f) / 0.6f);
        const float sub = std::sin(kTau * 55.0f * t) * env;
        float chord = 0.0f;
        for (int k = 0; k < 5; ++k) {
            const float jitter = rng.Randf() * 0.02f;
            chord += std::sin(kTau * freqs[k] * t + jitter) / (1.0f + k);
        }
        s[i] = sub * 0.6f + chord * env * 0.25f;
    }
    return Reverb(s, 0.4f, 1.4f, 0.85f, 0.4f, 1.5f);
}

// Monitor encendiendose: chasquido del rele, silbido agudo de la fuente que
// sube y un zumbido corto de la retroiluminacion.
Buf MonitorOn(Rng& rng) {
    Buf s(Len(1.0f));
    Biquad bp = Biquad::Bandpass(3000.0f, 3.0f);
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float r = rng.Range(-1.0f, 1.0f);
        const float click = bp.Process(r) * Ad(t, 0.0005f, 0.01f) * 1.5f;
        ph += kTau * Lerp(6000.0f, 9500.0f, std::min(t / 0.5f, 1.0f)) / kSr;
        const float whine = std::sin(ph) * Smoothstep(0.02f, 0.15f, t) * std::exp(-t / 0.45f) * 0.12f;
        const float hum = SoftSquare(kTau * 120.0f * t, 2.0f) * Ad(t - 0.05f, 0.05f, 0.3f) * 0.25f;
        s[i] = click + whine + hum;
    }
    return Reverb(s, 0.2f, 0.6f, 0.6f, 0.5f, 0.4f);
}

// Disparo de un laser: zumbido que cae de tono con chisporroteo, y cola que
// sigue sonando mientras el haz se asienta.
Buf BeamFire(Rng& rng) {
    Buf s(Len(0.9f));
    Biquad bp = Biquad::Bandpass(2500.0f, 2.0f);
    float ph = 0.0f, ph2 = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float f = Lerp(1400.0f, 220.0f, std::min(t / 0.25f, 1.0f));
        ph += kTau * f / kSr;
        ph2 += kTau * f * 1.51f / kSr;
        const float zap = (SoftSquare(ph, 2.5f) * 0.6f + std::sin(ph2) * 0.3f) * Ad(t, 0.002f, 0.18f);
        const float buzz = SoftSquare(kTau * 110.0f * t, 1.5f) * Ad(t - 0.05f, 0.05f, 0.35f) * 0.25f;
        const float r = rng.Range(-1.0f, 1.0f);
        const float crackle = bp.Process(r) * Ad(t, 0.001f, 0.08f) * 0.7f;
        s[i] = zap + buzz + crackle;
    }
    return Reverb(s, 0.4f, 1.3f, 0.82f, 0.4f, 1.2f);
}

// Ignicion del escudo: grave enorme que se abre, con un barrido brillante.
Buf ShieldIgnite(Rng& rng) {
    Buf s(Len(2.4f));
    Biquad bp = Biquad::Bandpass(400.0f, 1.0f);
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        ph += kTau * Lerp(90.0f, 38.0f, std::min(t / 0.8f, 1.0f)) / kSr;
        const float boom = std::tanh(2.4f * std::sin(ph)) * Ad(t, 0.004f, 0.9f);
        if (i % 64 == 0) bp.SetBandpass(Lerp(300.0f, 5000.0f, std::min(t / 1.2f, 1.0f)), 1.0f);
        const float r = rng.Range(-1.0f, 1.0f);
        const float sweep = bp.Process(r) * Smoothstep(0.0f, 0.2f, t) * std::exp(-t / 0.9f) * 0.6f;
        const float shimmer = (std::sin(kTau * 880.0f * t) + std::sin(kTau * 1318.5f * t) * 0.6f) *
                              Ad(t - 0.1f, 0.3f, 0.8f) * 0.08f;
        s[i] = boom * 0.9f + sweep + shimmer;
    }
    return Reverb(s, 0.5f, 1.6f, 0.87f, 0.35f, 2.0f);
}

// Interruptor grande que corta: golpe seco y el zumbido que muere.
Buf BreakerOff(Rng& rng) {
    Buf s(Len(1.2f));
    OnePole lp(700.0f);
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float noise = rng.Range(-1.0f, 1.0f);
        ph += kTau * Lerp(60.0f, 35.0f, std::min(t / 0.15f, 1.0f)) / kSr;
        const float thunk = std::tanh(2.0f * std::sin(ph)) * Ad(t, 0.001f, 0.12f);
        const float snap = lp.Lp(noise) * std::exp(-t / 0.012f) * 2.0f;
        // Zumbido de 100 Hz que baja de tono y se apaga.
        const float f = 100.0f * (1.0f - 0.3f * std::min(t / 0.6f, 1.0f));
        const float buzz = SoftSquare(kTau * f * t, 2.0f) * std::exp(-t / 0.25f) * 0.2f;
        s[i] = thunk * 0.8f + snap * 0.5f + buzz;
    }
    return Reverb(s, 0.5f, 1.5f, 0.86f, 0.35f, 1.6f);
}

// Sirena de contencion en bucle (2,4 s y ciclos enteros): dos tonos que suben
// y bajan, con un poco de distorsion.
Buf Siren() {
    Buf s(Len(2.4f));
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        // Barrido 520 <-> 780 Hz dos veces por bucle (seno: sin saltos).
        const float f = 650.0f + 130.0f * std::sin(kTau * t / 1.2f);
        ph += kTau * f / kSr;
        s[i] = SoftSquare(ph, 2.0f) * 0.6f + std::sin(ph * 2.0f) * 0.15f;
    }
    return s;
}

// Chispazo electrico corto.
Buf Spark(Rng& rng) {
    Buf s(Len(0.35f));
    Biquad bp = Biquad::Bandpass(4500.0f, 1.5f);
    float crack = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        if (rng.Randf() < 0.004f * std::exp(-t / 0.1f)) crack = 1.0f;
        crack *= 0.992f;
        const float r = rng.Range(-1.0f, 1.0f);
        s[i] = bp.Process(r) * (crack + Ad(t, 0.0005f, 0.02f)) * 1.5f;
    }
    return Reverb(s, 0.25f, 0.8f, 0.7f, 0.5f, 0.3f);
}

// El escudo estalla: vidrio que se rompe en mil pedazos con un golpe grave.
Buf GlassShatter(Rng& rng) {
    Buf s(Len(2.2f));
    Biquad bp = Biquad::Bandpass(6000.0f, 2.0f);
    struct Partial {
        float f, at, decay;
    };
    std::vector<Partial> partials;
    for (int k = 0; k < 24; ++k) {
        Partial p;
        p.f = rng.Range(2500.0f, 9000.0f);
        p.at = rng.Range(0.0f, 0.9f);
        p.decay = rng.Range(0.05f, 0.4f);
        partials.push_back(p);
    }
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        float tinkle = 0.0f;
        for (const Partial& p : partials) {
            const float dt = t - p.at;
            if (dt >= 0.0f) tinkle += std::sin(kTau * p.f * dt) * std::exp(-dt / p.decay) * 0.12f;
        }
        const float r = rng.Range(-1.0f, 1.0f);
        const float burst = bp.Process(r) * Ad(t, 0.001f, 0.25f);
        ph += kTau * Lerp(80.0f, 40.0f, std::min(t / 0.3f, 1.0f)) / kSr;
        const float thump = std::sin(ph) * Ad(t, 0.002f, 0.3f);
        s[i] = tinkle + burst * 0.9f + thump * 0.8f;
    }
    return Reverb(s, 0.45f, 1.5f, 0.85f, 0.35f, 1.8f);
}

// Implosion: todo se chupa hacia dentro (ruido que se cierra y sube) y un
// silencio seco al final.
Buf Implosion(Rng& rng) {
    Buf s(Len(0.5f));
    Biquad bp = Biquad::Bandpass(200.0f, 1.0f);
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float k = t / 0.5f;
        if (i % 32 == 0) bp.SetBandpass(Lerp(150.0f, 4000.0f, k * k), 1.0f);
        ph += kTau * Lerp(40.0f, 900.0f, k * k * k) / kSr;
        const float env = std::pow(k, 2.0f) * (1.0f - Smoothstep(0.92f, 1.0f, k));
        const float r = rng.Range(-1.0f, 1.0f);
        s[i] = (bp.Process(r) * 0.9f + std::sin(ph) * 0.5f) * env;
    }
    return s;
}

// La explosion final: impacto enorme, rugido largo y escombros.
Buf Explosion(Rng& rng) {
    Buf s(Len(6.0f));
    OnePole lp(300.0f), lp2(1200.0f);
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float noise = rng.Range(-1.0f, 1.0f);
        ph += kTau * Lerp(55.0f, 22.0f, std::min(t / 1.5f, 1.0f)) / kSr;
        const float sub = std::tanh(3.0f * std::sin(ph)) * Ad(t, 0.003f, 2.2f);
        const float roar = lp.Lp(noise) * Ad(t, 0.01f, 2.5f) * 2.5f;
        const float crack = lp2.Lp(noise) * std::exp(-t / 0.08f) * 2.0f;
        float debris = 0.0f;
        if (rng.Randf() < 0.002f * std::exp(-t / 2.0f)) debris = rng.Range(-1.0f, 1.0f);
        s[i] = std::tanh(sub * 1.2f + roar + crack + debris * 0.5f);
    }
    return Reverb(s, 0.5f, 1.8f, 0.9f, 0.3f, 3.0f);
}

// Congelamiento: crujido de hielo que se extiende y un tono frio que baja.
Buf CryoFreeze(Rng& rng) {
    Buf s(Len(7.0f));
    Biquad bp = Biquad::Bandpass(3500.0f, 3.0f);
    float ph = 0.0f, crack = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float k = t / 7.0f;
        if (rng.Randf() < 0.002f * std::sin(k * kPi)) crack = rng.Range(0.5f, 1.0f);
        crack *= 0.996f;
        const float r1 = rng.Range(-1.0f, 1.0f);
        const float ice = bp.Process(r1) * crack * 1.4f;
        ph += kTau * Lerp(900.0f, 300.0f, k) / kSr;
        const float tone = (std::sin(ph) + 0.4f * std::sin(ph * 2.01f)) * std::sin(k * kPi) * 0.12f;
        const float r2 = rng.Range(-1.0f, 1.0f);
        const float hiss = bp.Process(r2) * 0.05f * (1.0f - k);
        s[i] = ice + tone + hiss;
    }
    return Reverb(s, 0.45f, 1.6f, 0.86f, 0.3f, 2.0f);
}

// Final desbloqueado: arpegio brillante y corto.
Buf EndingUnlock() {
    Buf s(Len(1.2f));
    const float notes[4][2] = {{0.0f, 659.25f}, {0.09f, 880.0f}, {0.18f, 1108.73f}, {0.27f, 1318.5f}};
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        float v = 0.0f;
        for (const auto& nt : notes) {
            const float dt = t - nt[0];
            if (dt >= 0.0f) {
                v += (std::sin(kTau * nt[1] * dt) + 0.3f * std::sin(kTau * nt[1] * 2.0f * dt)) *
                     Ad(dt, 0.003f, 0.35f);
            }
        }
        s[i] = v * 0.4f;
    }
    return Echo(s, 0.13f, 0.35f, 0.6f);
}

// Onda expansiva: un golpe grave que se siente en el pecho, un soplo que pasa
// de largo (el frente cruzando la sala) y un retumbar metalico.
Buf Shockwave(Rng& rng) {
    Buf s(Len(2.6f));
    Biquad bp = Biquad::Bandpass(300.0f, 0.8f);
    OnePole lp(160.0f);
    float ph = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        if (i % 64 == 0) {
            // El soplo sube y baja de tono como algo que pasa rapido.
            bp.SetBandpass(Lerp(250.0f, 1800.0f, std::sin(std::clamp(t / 1.2f, 0.0f, 1.0f) * kPi)), 0.9f);
        }
        ph += kTau * Lerp(62.0f, 30.0f, std::min(t / 0.8f, 1.0f)) / kSr;
        const float thump = std::tanh(2.5f * std::sin(ph)) * Ad(t, 0.004f, 0.55f);
        const float r1 = rng.Range(-1.0f, 1.0f);
        const float whoosh = bp.Process(r1) * std::sin(std::clamp(t / 1.3f, 0.0f, 1.0f) * kPi) * 0.8f;
        const float r2 = rng.Range(-1.0f, 1.0f);
        const float rumble = lp.Lp(r2) * Ad(t, 0.05f, 1.2f) * 3.0f;
        s[i] = thump + whoosh + rumble;
    }
    return Reverb(s, 0.45f, 1.8f, 0.88f, 0.4f, 2.0f);
}

// Metal que cruje y se dobla: algo que esta a punto de arrancarse.
Buf MetalGroan(Rng& rng) {
    Buf s(Len(1.1f));
    Biquad bp = Biquad::Bandpass(700.0f, 6.0f);
    float ph = 0.0f, tick = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float k = t / 1.1f;
        // Friccion: pulsos irregulares que excitan un resonador metalico.
        if (rng.Randf() < 0.012f + 0.03f * k) tick = rng.Range(0.4f, 1.0f);
        tick *= 0.97f;
        ph += kTau * (90.0f + 25.0f * std::sin(t * 7.0f) - 30.0f * k) / kSr;
        const float r = rng.Range(-1.0f, 1.0f);
        const float ring = bp.Process(tick * r) * 4.0f;
        const float groan = SoftSquare(ph, 3.0f) * 0.18f * std::sin(k * kPi);
        s[i] = ring + groan;
    }
    return Reverb(s, 0.4f, 1.4f, 0.82f, 0.35f, 1.0f);
}

// Engullido: el objeto se estira hacia el horizonte (tono que cae), se deshace
// en crujidos y todo termina en un chasquido sordo.
Buf Devour(Rng& rng) {
    Buf s(Len(2.2f));
    Biquad bp = Biquad::Bandpass(2000.0f, 1.2f);
    float ph = 0.0f, crack = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        const float k = t / 2.0f;
        const float kc = std::min(k, 1.0f);
        if (i % 64 == 0) bp.SetBandpass(Lerp(3000.0f, 120.0f, kc), 1.2f);
        ph += kTau * Lerp(420.0f, 25.0f, std::pow(kc, 0.7f)) / kSr;
        const float fall = (std::sin(ph) + 0.35f * SoftSquare(ph * 0.5f, 2.0f)) * std::sin(kc * kPi) * 0.5f;
        const float r1 = rng.Range(-1.0f, 1.0f);
        const float suck = bp.Process(r1) * std::min(k * 2.0f, 1.0f) * 0.7f;
        if (rng.Randf() < 0.004f * (1.0f - k)) crack = rng.Range(0.6f, 1.0f);
        crack *= 0.985f;
        const float r2 = rng.Range(-1.0f, 1.0f);
        const float crunch = r2 * crack * 0.6f;
        float end = 0.0f;
        if (t > 1.9f) end = std::sin(kTau * 45.0f * (t - 1.9f)) * Ad(t - 1.9f, 0.003f, 0.12f) * 1.2f;
        s[i] = (fall + suck + crunch) * (1.0f - Smoothstep(1.85f, 1.95f, t)) + end;
    }
    return Reverb(s, 0.4f, 1.6f, 0.86f, 0.4f, 1.5f);
}

// Encendido de luces industriales: golpe de interruptor grande con arco
// electrico, "tinks" de los balastos mientras los tubos pelean por prender
// (sincronizados con el parpadeo de la intro: 0,40 y 0,47 s) y el zumbido de
// red que arranca temblando y se asienta.
Buf LightsOn(Rng& rng) {
    Buf s(Len(1.6f));
    OnePole clickHp(3000.0f), arcLp(1200.0f), buzzLp(1800.0f);
    Biquad tinkBp = Biquad::Bandpass(4500.0f, 8.0f);
    float thumpPh = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        // Interruptor: golpe grave + clic metalico + resonancias de la caja.
        thumpPh += kTau * Lerp(90.0f, 45.0f, std::min(t / 0.12f, 1.0f)) / kSr;
        const float thump = std::tanh(2.0f * std::sin(thumpPh)) * Ad(t, 0.002f, 0.08f);
        const float r1 = rng.Range(-1.0f, 1.0f);
        const float click = clickHp.Hp(r1) * std::exp(-t / 0.003f);
        const float ring =
            (std::sin(kTau * 1800.0f * t) + 0.7f * std::sin(kTau * 2650.0f * t)) * std::exp(-t / 0.05f) * 0.25f;
        // Arco: rafaga de ruido grave, el "bang".
        const float r2 = rng.Range(-1.0f, 1.0f);
        const float arc = arcLp.Lp(r2) * std::exp(-t / 0.12f) * 2.2f;
        // Balastos: dos tinks agudos.
        float tinkIn = 0.0f;
        for (float at : {0.40f, 0.47f}) {
            if (t >= at && t < at + 0.002f) tinkIn += rng.Range(-1.0f, 1.0f) * 6.0f;
        }
        const float tink = tinkBp.Process(tinkIn);
        // Zumbido: 120 Hz con armonicos, entra en 0,40 s temblando (el
        // parpadeo) y baja a un nivel de fondo.
        float buzz = 0.0f;
        if (t >= 0.40f) {
            const float bt = t - 0.40f;
            const float raw = std::tanh(3.0f * std::sin(kTau * 120.0f * t)) + 0.3f * std::sin(kTau * 240.0f * t);
            const float flutter = bt > 0.2f ? 1.0f : (0.4f + 0.6f * static_cast<float>(static_cast<int>(bt * 40.0f) % 2));
            const float env = Smoothstep(0.0f, 0.03f, bt) * Lerp(1.0f, 0.35f, Smoothstep(0.2f, 1.2f, bt));
            buzz = buzzLp.Lp(raw) * flutter * env * 0.3f;
        }
        s[i] = thump * 0.9f + click * 0.5f + ring + arc * 0.6f + tink + buzz;
    }
    return s;
}

// El PUUMMM: el golpe de un banco de luces industriales encendiendose en una
// nave. Sub-grave que cae, golpe de cuerpo, resonancia metalica del contactor y
// una reverb larga de espacio grande. Suena junto con lights_on.
Buf LightsBoom(Rng& rng) {
    Buf s(Len(1.6f));
    OnePole hitLp(800.0f);
    // Parciales inarmonicos de una pieza grande de metal: suena a maquinaria,
    // no a nota musical.
    const float metal[4][2] = {{173.0f, 0.9f}, {419.0f, 0.55f}, {697.0f, 0.35f}, {1033.0f, 0.2f}};
    float subPh = 0.0f, bodyPh = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = i / kSr;
        // Sub: 60 -> 32 Hz, caida larga, saturado para que se oiga en parlantes
        // chicos (los armonicos llevan el grave).
        subPh += kTau * Lerp(60.0f, 32.0f, Smoothstep(0.0f, 0.6f, t)) / kSr;
        const float sub = std::tanh(2.5f * std::sin(subPh)) * Ad(t, 0.003f, 0.7f);
        // Cuerpo: el "PUM" del frente, 110 -> 55 Hz.
        bodyPh += kTau * Lerp(110.0f, 55.0f, std::min(t / 0.15f, 1.0f)) / kSr;
        const float body = std::sin(bodyPh) * Ad(t, 0.002f, 0.15f);
        // Impacto: ruido grave muy corto.
        const float r = rng.Range(-1.0f, 1.0f);
        const float hit = hitLp.Lp(r) * std::exp(-t / 0.03f) * 3.0f;
        float clang = 0.0f;
        for (const auto& m : metal) clang += std::sin(kTau * m[0] * t) * std::exp(-t / m[1]) * 0.12f;
        clang *= Ad(t, 0.004f, 10.0f);
        s[i] = sub * 0.85f + body * 0.6f + hit * 0.5f + clang;
    }
    // Nave industrial: cola larga y oscura.
    return Reverb(s, 0.45f, 1.35f, 0.86f, 0.35f, 2.2f);
}

// Zumbido de fluorescentes en bucle (2 s exactos: 240 ciclos de 120 Hz, el
// bucle no tiene costura). Pensado para sonar bajito de fondo en la sala.
Buf FluoroHum(Rng& rng) {
    const int n = Len(2.0f);
    Buf s(static_cast<size_t>(n));
    OnePole lp(1500.0f), hiss(6000.0f);
    // Se sintetiza el doble y se guarda la segunda mitad: los filtros ya estan
    // en regimen, asi el ultimo sample empalma con el primero (sin clic).
    for (int i = 0; i < n * 2; ++i) {
        const float t = i / kSr;
        const float raw = std::tanh(2.5f * std::sin(kTau * 120.0f * t)) + 0.25f * std::sin(kTau * 240.0f * t) +
                          0.1f * std::sin(kTau * 360.0f * t);
        // Vaiven lento (1 Hz = 2 ciclos en el bucle) para que no suene muerto.
        const float sway = 0.85f + 0.15f * std::sin(kTau * 1.0f * t);
        const float r = rng.Range(-1.0f, 1.0f);
        const float v = lp.Lp(raw) * sway + hiss.Lp(r) * 0.05f;
        if (i >= n) s[static_cast<size_t>(i - n)] = v;
    }
    return s;
}

} // namespace

const std::vector<std::string>& UiNames() {
    static const std::vector<std::string> names = {
        "crt_click", "crt_hover", "crt_ok",   "crt_power_on", "crt_power_off", "menu_click", "menu_hover",
        "menu_appear", "pause_in", "pause_out", "view_close", "view_open",     "crt_type"};
    return names;
}

const std::vector<std::string>& RoomNames() {
    static const std::vector<std::string> names = {
        "lights_on",  "lights_boom",   "fluoro_hum",   "panel_button",  "cover_slide", "lever_tick",
        "lever_clack", "laser_rise",   "laser_lock",   "plasma_ignite", "plasma_hum",  "flood_on",
        "portal_on",  "monitor_on",    "beam_fire",    "shield_ignite", "breaker_off", "siren",
        "spark",      "glass_shatter", "implosion",    "explosion",     "cryo_freeze", "ending_unlock",
        "shockwave",  "metal_groan",   "devour"};
    return names;
}

Bank BuildUi() {
    Rng rng(7157);
    Bank out;
    // El orden de las llamadas importa: comparten generador, como en el
    // original. Por eso cada una va en su propia sentencia y no dentro de un
    // inicializador de mapa, cuyo orden de evaluacion C++ no garantiza.
    out["crt_click"] = {Finish(CrtClick(rng), 0.55f)};
    out["crt_hover"] = {Finish(CrtHover(), 0.18f)};
    out["crt_ok"] = {Finish(CrtOk(), 0.22f)};
    out["crt_power_on"] = {Finish(CrtPowerOn(rng), 0.7f)};
    out["crt_power_off"] = {Finish(CrtPowerOff(rng), 0.65f)};
    out["menu_click"] = {Finish(MenuClick(rng), 0.45f)};
    out["menu_hover"] = {Finish(MenuHover(), 0.14f)};
    out["menu_appear"] = {Finish(MenuAppear(rng), 0.3f)};
    out["pause_in"] = {Finish(PauseSweep(rng, true), 0.32f)};
    out["pause_out"] = {Finish(PauseSweep(rng, false), 0.3f)};
    out["view_close"] = {Finish(ViewShift(rng, true), 0.3f)};
    out["view_open"] = {Finish(ViewShift(rng, false), 0.26f)};
    std::vector<Sound> types;
    for (int i = 0; i < 5; ++i) {
        Buf b = CrtType(rng);
        const float peak = rng.Range(0.2f, 0.28f);
        types.push_back(Finish(std::move(b), peak));
    }
    out["crt_type"] = std::move(types);
    return out;
}

Bank BuildRoom() {
    Rng rng(9203);
    Bank out;
    out["lights_on"] = {Finish(LightsOn(rng), 0.7f)};
    out["lights_boom"] = {Finish(LightsBoom(rng), 0.8f)};
    out["fluoro_hum"] = {Finish(FluoroHum(rng), 0.25f, true)};
    out["panel_button"] = {Finish(PanelButton(rng), 0.6f)};
    out["cover_slide"] = {Finish(CoverSlide(rng), 0.45f)};
    out["lever_tick"] = {Finish(LeverTick(rng), 0.35f)};
    out["lever_clack"] = {Finish(LeverClack(rng), 0.55f)};
    out["laser_rise"] = {Finish(LaserRise(rng), 0.5f)};
    out["laser_lock"] = {Finish(LaserLock(rng), 0.75f)};
    out["plasma_ignite"] = {Finish(PlasmaIgnite(rng), 0.55f)};
    out["plasma_hum"] = {Finish(PlasmaHum(rng), 0.3f, true)};
    out["flood_on"] = {Finish(FloodOn(rng), 0.6f)};
    out["portal_on"] = {Finish(PortalOn(rng), 0.5f)};
    out["monitor_on"] = {Finish(MonitorOn(rng), 0.4f)};
    out["beam_fire"] = {Finish(BeamFire(rng), 0.55f)};
    out["shield_ignite"] = {Finish(ShieldIgnite(rng), 0.7f)};
    out["breaker_off"] = {Finish(BreakerOff(rng), 0.6f)};
    out["siren"] = {Finish(Siren(), 0.35f, true)};
    out["spark"] = {Finish(Spark(rng), 0.45f)};
    out["glass_shatter"] = {Finish(GlassShatter(rng), 0.7f)};
    out["implosion"] = {Finish(Implosion(rng), 0.7f)};
    out["explosion"] = {Finish(Explosion(rng), 0.95f)};
    out["cryo_freeze"] = {Finish(CryoFreeze(rng), 0.55f)};
    out["ending_unlock"] = {Finish(EndingUnlock(), 0.45f)};
    out["shockwave"] = {Finish(Shockwave(rng), 0.9f)};
    out["metal_groan"] = {Finish(MetalGroan(rng), 0.6f)};
    out["devour"] = {Finish(Devour(rng), 0.8f)};
    return out;
}

std::vector<float> Resample(const std::vector<float>& in, float pitch) {
    if (in.empty() || !(pitch > 0.0f) || std::fabs(pitch - 1.0f) < 1e-4f) return in;
    const size_t n = static_cast<size_t>(static_cast<double>(in.size()) / pitch);
    std::vector<float> out(std::max<size_t>(n, 1));
    for (size_t i = 0; i < out.size(); ++i) {
        const double src = static_cast<double>(i) * pitch;
        const size_t a = static_cast<size_t>(src);
        const float frac = static_cast<float>(src - static_cast<double>(a));
        const float va = a < in.size() ? in[a] : 0.0f;
        const float vb = a + 1 < in.size() ? in[a + 1] : 0.0f;
        out[i] = va + (vb - va) * frac;
    }
    return out;
}

} // namespace anomaly::synth

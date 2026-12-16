// Ejercita el audio contra el motor de verdad, igual que los otros *Check.
//
// Dos mitades, y son distintas a proposito:
//
//  - El MEZCLADOR se comprueba con su propia instancia, mezclando a memoria
//    sin tocar el dispositivo. Asi las cuentas son exactas y repetibles: una
//    prueba de audio que dependa de que haya altavoces no es una prueba.
//  - El RELOJ DE PISTA se comprueba con el servicio de verdad sonando,
//    porque lo que hay que verificar es justo lo que solo pasa cuando hay un
//    dispositivo entregando cuadros.
//
// El STREAMING cae en las dos mitades, y por eso esta en las dos. Su parte
// determinista se comprueba a memoria, y se apoya en que abrir un stream
// decodifica un cuarto de segundo por adelantado (AudioStream::kPrimeSeconds):
// mientras la prueba no pida mas que eso, el resultado no depende de como vaya
// el hilo decodificador y sale igual en todas las corridas. Lo que si depende
// de el - que alimente una pista de verdad durante medio segundo - se comprueba
// en la otra mitad, con el dispositivo sonando.
//
// Los archivos de sonido los FABRICA la prueba. Es a proposito: una prueba que
// necesite un .mp3 de 8 MB en el repositorio no la corre nadie, y un .wav
// sintetizado ejercita dr_wav de punta a punta igual.
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"
#include "Engine/Audio/AudioService.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/GameTime.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Services/Music.h"

#include "Engine/Diagnostics/Log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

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

// --- Los dos formatos que la prueba NO se puede fabricar -------------------
//
// El .wav lo escribe esta prueba con 44 bytes de cabecera. Un .mp3 y un .ogg
// no: haria falta un codificador, y meter uno en el motor para poder probar el
// decodificador seria construir el problema al reves.
//
// Asi que van INCRUSTADOS, en base64, y se escriben al directorio temporal
// como el .wav. La alternativa era dejarlos como archivos en el proyecto, y no
// se puede: un script no tiene forma de saber donde esta la raiz de su
// proyecto - solo ve CurrentExecutableDir() - asi que no podria encontrarlos.
//
// Son un tono de 0,12 s. El mp3 va MONO y el ogg ESTEREO, con 440 Hz en el
// canal izquierdo y 660 en el derecho, para que entre los dos ejerciten los
// dos caminos de canales del stream.
// 627 bytes.
const char* const kTonoMp3 =
    "//sQxAAABHwRb7QwgDCqCKqDNlAAAABKbjmFsADu5wIAAAZB8HwfPggCAIawf5R2XB8P/+/lPP8oDQoE2kAGAxEgMJIjTg9w"
    "gV0XQ8koWDOVR/l4CgXwFEg9+HgVO9QNCX51Si5pc0z/+xLEAgPFFB0yHeAAKJ+EJIG/bE0HAJREA4YAIGRm7tgmVoMeYYgO"
    "pgpAZmAyBMYEIDxgSgLF4skqQ5iAoZqem6SRiTj2m/56Wb5Y95iWBSHBs5nqKZoeGaupjIqtSX2AyjDQ4w4dMdP/+xDEA4PE"
    "qB8oDfsiaKkEJEG/7E2DPoMwrxvjUO4cNOsbQwngbTXMAgZuqHV+awbNpaMQAGMjJoCIcbSmCuBEBkqKGQZIwERGCxgXJzTw"
    "aQqGfpZnkYY8PKXxinA6MmLzLUQ0B3N59P/7EsQFA8UwIyAN/0JgqwRkQb/sTTBLAxUyD9hVMgGDAzBEQNI2TEypI4zM7/g3"
    "ZZA1+rPUB5jQoaKgnHThgsoQSZMEgOmSkhBpgtAFkc67mjqpniYZ3ImOj6uI3SZkKjAxAVMAMAMwEv/7EMQEgAWIISoV4AAo"
    "rQ5wtxRwAgeDDCDoMWQqo0DsNDU/AWMBIB8wAADi+CIw4CKBgHUk3/viAAAP+BwOBwOBwOAAAAIeRlctHIohtE6f8NlvxuL2"
    "/z2cz/yDhj+aD/9MwUoigQGZ//sSxAIABOhFaBkigAAAADSDgAAELwLqLCUjLHsgjqxAJo+MDwqvxcHAvyocM/CAsHPzYJi3"
    "9AEqTEFNRTMuMTAwqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqq";

// 4364 bytes.
const char* const kTonoOgg =
    "T2dnUwACAAAAAAAAAAAK4rtvAAAAAMXq2JABHgF2b3JiaXMAAAAAAkSsAAAAAAAAyK8AAAAAAADJAU9nZ1MAAAAAAAAAAAAA"
    "CuK7bwEAAAAsNsCGEET//////////////////8UDdm9yYmlzNAAAAFhpcGguT3JnIGxpYlZvcmJpcyBJIDIwMjAwNzA0IChS"
    "ZWR1Y2luZyBFbnZpcm9ubWVudCkAAAAAAQV2b3JiaXMhQkNWAQAAAQAUY1YpZplSkluKGXOYMWcZY9RaiiWEFEIopXNWW6sp"
    "tZpayrnFnHPOlWJSKUWZUlBbihljUikGGVMSW2khhBRCB6FzEltpraXYWmo5tpxzrZVSTimkGFOISuiYUkwppBhTikronHPQ"
    "OeacU4xKCDWVWlPJMYWUW0spdE5CB6mEzlJLsXSQSgcldFA6azmVElMpnWNWQmq5pRxTyq2mmHOMgdCQVQAAAQDAQBAasgoA"
    "UAAAEIahKIoChIasAgAyAAAE4CiO4iiSIjmSYzkWEBqyCgAAAgAQAADAcBRJkRTL0RxN0izN0jxTlmVZlmVZlmVZll3XdV0g"
    "NGQVAAABAEAoBxnFGBCElLISCA1ZBQAgAAAAgijDEANCQ1YBAAABAAhRHiHmoaPee+8Rch4h5h2D3nvvIbReOeqhpN577733"
    "Hnvvuffee++RYV4h56GT3nvvEWIcGcWZct577yGknDHonYPee++9955z7jnX3nvvnaPeQemp1N5775WTXjHpnaNee+8l1R5C"
    "6qWk3nvvvffee++999577733nnvvvffee++t595q77333nvvvffee++9995777333nvvvffee++B0JBVAAAQAABhGDaIccek"
    "99p7YZgnhmnnpPeee+WoZwx6CrH3nnvvvdfee++99957IDRkFQAACAAAIYQQUkghhRRSSCGGGGLIIYccgggqqaSiiiqqqKKK"
    "Kqoso4wyyiiTjDLKLKOOOuqow85CCimk0koLrbRUW28t1R6EEEIIIYQQQgghhBC+9x4IDVkFAIAAADDGGGOMQQghhBBCSCml"
    "lGKKKaaYAkJDVgEAgAAAAgAAACxJkzRHczzHczzHUzxHdERHdERHlERJtERN9ERRNEVVtEXd1E3d1E1d1U3btVVbtmVd111d"
    "12Vd1mVd13Vd13Vd13Vd13Vdt4HQkFUAAAgAAGGQQQYZhBBCSCGFlFKKMcYYc845IDRkFQAACAAgAAAAQHEUR3EcyZEkybIs"
    "zfIszxI1UzM1U3M1V3NFV3VN13RV13VN13RNV3RV13VdV3VV13Vd13Vd1zRd13Vd03Vd13Vd13Vd13VdFwgNWQUASAAA6DiO"
    "4ziO4ziO4ziOJAGhIasAABkAAAEAKIriOI7jOJIkSZalWZrlWaImaqKoiq7pAqEhqwAAQAAAAQAAAAAAKJaiKZqkaZqmWZqm"
    "aZqmaZqmaZqmaZqmaZqmaZqmaZqmaZqmaZqmaZqmaZqmaZqmaZqmaZqmaZqmaRoQGrIKAJAAAFBxHMdxHMeRHMmRHEcCQkNW"
    "AQAyAAACAFAMR3EcR5IsyZI0y7I0TfNEUXRN1TRd0wRCQ1YBAIAAAAIAAAAAAFAsSZM0TdM0SZM0SZM0TdM0R9M0TdM0TdM0"
    "TdM0TdM0TdM0TdM0TdM0TdM0TdM0TdM0TdMsy7Isy7IsIDRkJQAQBQBAQsst9tozgDST2HtolHfUe68N89Bq7yViGlrNOXZQ"
    "S4s1xxAy5ai12jlkkKPWS6mQclACoSErBIDQDACD4wCSpgGSpgEAAAAAAACA5HmAJ4qAJpoAAAAAAAAAIHkeoJki4JkiAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAACS5wGeaQKe"
    "aAIAAAAAAACAZpqAKKqAqaoAAAAAAAAAoJkmIKoiYKoqAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAACS5wGeaQKeaQIAAAAAAACAZpqAqaqAKKoAAAAAAAAAoJkmYKoqIKoiAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAACAAACAAAcAgAALodCQFQFAnACAwXE0CwAAHEnSNAAAcCRJ0wAA"
    "wNI0UQQAAEvTRBEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAQAAAwIADAECACWWg0JCVAEAUAIDBUDQNYFkAywJoGkDTAKIH8DyAaQIAAQAABQ4AAAE2aEosDlBoyEoAIAoAwKAolmVZ"
    "ngfL0jRRhGVpmihC0zzPNKFpnmeaEEVRNE2IoiiaJkzTNFUVmKaqCgAAKHAAAAiwQVNicYBCQ1YCACEBAAZHsSxN8zzPE0XT"
    "NE1omueJoiiapmmqKjTN80RRFE3TNFUVmuZ5oiiKpqmqqgtN8zxRFEXTVFVVheeJoiiapmmqquvC80RRFE3TVFXVdSGKpmia"
    "pqmqquq6QBRN0zRV1XVdF4iiaZqqqrquLANRNE3TVFXXlWVgmqqpqqoru7IMUE1VdV3XlWWAqrqu68qybANU1XVdV5ZlG+C6"
    "rizLsmzbAFxXdmXZtgUAABw4AAAEGEEnGVUWYaMJFx6AQkNWBABRAACAMUwpppRRSkJIITRKSQglhExKSqmllEFIqaRSMgip"
    "pFRKJiWl1FLKIKRSUikZhFRKKqUAALADBwCwAwuh0JCVAEAeAABgjFKMOeeclJIp55xzTkrJFGPOOSelZMw555yTUjLmnHPO"
    "SSmdcw5CCKWUzjkHIYRSSgghhBBCKaWUEEIIoZRSSgghhFBKKSWEEEIoAACowAEAIMBGkc0JRoIKDVkJAKQCABgcx7I0zfNE"
    "0TQtSdI0z/M8UVRVTZI0zfM8TzRVled5niiKommqKs/zPFEURdNUVa4riqJpmqqqumRZFEXRNFVVdWGapqmqruvKME3TVFXX"
    "lV3YtmqqrivLNnRdVV3VdW0ZuK7ryrJtA1l2XVmWbQEA4AkOAEAFNqyOcFI0FlhoyEoAIAMAgCAEIaUUQkophJRSCCmlEBIA"
    "ADDgAAAQYEIZKDRkRQAQJwAAMEapo5RSQwmllFJKKaWUUioppZRSSimllFJKKaWUUioppZRSSimllFJKKaWUUkoppZRSSiml"
    "lFJKKaWUUkoppZRSSimllFJKKaWUUkopo5RSSimllFJKKaWUUkoplZRSSimllFJKKaWUUkoppZJSSimllFJKKaWUUkoppZRS"
    "SimllFJKKaWUUkoppZRSSimllFJKKaWUUkoppZRSRymllFJKKaWUUkoppZRSSimllFJKKaWUUkoppZRSSimllFJKKaWUUkop"
    "pZRSSimllFJKKaWUUkoppZRSSimllFJKKaWUUkoppZRSSimllFJKKaWUUkoppZRSSimllFJKKaWUUkoppZRSSimllFJKKaWU"
    "UkoppZRSSimllFJKKaWUUkoppZRSSimllFJKKaWUUkoppZRSSimllFJKKaWUUkoppZRSSimllFJKKaWUUkoppdZaa6211lpr"
    "rbXWWmuttdZaa6211lprrbXWWmuttdZaa6211lprrbXWWmuttdZaa6211lprrbXWCgDQjXAA0H0woQwUGrISAEgFAACMUco5"
    "KCWlVCHEmHNQQkotQogxB6W0VmPOmHNQUiqtpJw55yCkFFuLuZTOSWkt1VJySp2T0mKsOeacSymltdhiyTmXkkpMMeaYc46x"
    "pJRaqSnnWmMpLcVYa84555RSaim3nHPOraVUW6wFAGA2OABAJNiwOsJJ0VhgoSErAYCQAADEEKUYcw5CCCGEUFKqFGPOQQgh"
    "hBBKKZVizDkIIYQQQiklY8w5ByGEEEooqWSKMecghBBCKKWkjDnnHIQQQgihlJIx55yDEEIIoaSUOueccxBCCCGEVEpKnXMQ"
    "QgihhFJKSSmEEEIIIYQQUiophRBCCCGEUkpJJaUQQgghhBBCSKWklFIIIYQQQiklpZJSCqWEEEIIoaSUUkohhBBCCCGklFJK"
    "qZQQQgghhJRSSSmlFEIoIYRQAADAgQMAQIARdJJRZRE2mnDhASg0ZCUAEAUAwBjmmJMWFKAUc9JypiCE1GrwFFQMUgyagow5"
    "aLlz0jHGpIbSSuec1BRzbCm1HoxRzvjeBAAAIAgACDABBAYICkYhCBDGAAAEITJDJBRWwQKDMmhwmAcADxAREgFAYoKi1YUL"
    "0MUALtCFuxwQgiAIgiAsGoACJMCBE9zgCW/wBDdwAh1FSR0IAAAAAAAFAHwAACAUQEREM1dhcYGRobHB0eHxASIAAAAAAKIA"
    "8AEAgIQAERHNXIXFBUaGxgZHh8cHSAAAIIAAAAAAAAggAAEBAQAAAACAAAAAAAEBT2dnUwAErBQAAAAAAAAK4rtvAgAAAKu2"
    "GLIFLl4/aldkb/dXPmqvhz1AWwCAA+E7/v43/tYaQIjOfNzfND1miywQUGQfPjg4mLqUUkoAukvffGfbzGIAzhVIAnbpo3ia"
    "N2K/H7DXYwIQ+3w+nzdNs9eXZxKAxwgAAAAAAAAAAAAAAAAAAAAAAADg7DPeCO16hV6qHBkZkJFvNt+J7g937t65+9r9r795"
    "7e6dBN5LX70Xa6/imeBcwSSglz7ah2kD2Vtgj+cAAJ8D9vopANwBAAAAAAAAAAAAAAAAAAAAAAAAAAAofQcBACA8Fj4LX/wu"
    "etaITCiW3YQwr/CRPww34v0PsNeNaODF9Xq9Xv3gv0AAAAAAAABCCQAAAAAAAAAAAADg79Wfl69+v/y9vRgHuT9/c/zp6Pj4"
    "6PflytXfaHMeQDi443f99Q0g1NnNpY+aEHTYBADe2P2ns+FXRQLYMgCN3X8pG0oV62+D3cp5QOTr86ubHzwAAAAAAAAAAAAA"
    "AAAAAAAAAADA9avtM2e+/2nw4r8vLm4HYDIf3145m2zWbl96/+Jdk2nLBAA=";

std::vector<uint8_t> FromBase64(const char* text) {
    auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1; // el relleno '=' y cualquier otra cosa se ignoran
    };

    std::vector<uint8_t> out;
    int acumulado = 0;
    int bits = 0;
    for (const char* p = text; *p; ++p) {
        const int v = value(*p);
        if (v < 0) continue;
        acumulado = (acumulado << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<uint8_t>((acumulado >> bits) & 0xFF));
        }
    }
    return out;
}

bool WriteBytes(const std::wstring& path, const std::vector<uint8_t>& bytes) {
    std::ofstream file(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return file.good();
}

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[audio] OK   " : L"[audio] FALLA ") + what + L"  -  " + detail);
}

// Un tono, generado como los genera el juego: PCM de 16 bits mono. AN0NALY no
// tiene un solo archivo de sonido - sus 40 KB de sfx_synth.gd calculan cada
// efecto asi - o sea que esto no es un atajo de prueba, es el caso normal.
std::vector<int16_t> TonePcm(float seconds, float hz, float amplitude, int rate) {
    const int frames = static_cast<int>(seconds * rate);
    std::vector<int16_t> pcm(static_cast<size_t>(frames));
    for (int i = 0; i < frames; ++i) {
        const double phase = 2.0 * 3.14159265358979 * hz * (static_cast<double>(i) / rate);
        pcm[static_cast<size_t>(i)] = static_cast<int16_t>(std::sin(phase) * amplitude * 32767.0);
    }
    return pcm;
}

AudioClipPtr Tone(float seconds, float hz, float amplitude, int rate = 44100) {
    const std::vector<int16_t> pcm = TonePcm(seconds, hz, amplitude, rate);
    return MakeClipFromPcm16(pcm.data(), pcm.size(), 1, rate);
}

// Un .wav de 16 bits, escrito a mano.
//
// 44 bytes de cabecera y los datos. Se escriben los enteros tal cual estan en
// memoria, que en x86 ya es el orden que pide el formato (el de byte menos
// significativo primero); en una maquina del orden contrario esto habria que
// invertirlo, y este motor no corre en ninguna.
bool WriteWav(const std::wstring& path, const std::vector<int16_t>& pcm, int rate, int channels) {
    // Por std::filesystem::path y no por path.c_str(): el constructor de
    // ofstream que toma un wchar_t* es una extension de MSVC, y el que toma un
    // path es estandar. Aqui compilarian los dos, y depender del estandar
    // cuando cuesta lo mismo es la eleccion que no hay que revisar nunca mas.
    std::ofstream file(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
    if (!file) return false;

    const uint32_t dataBytes = static_cast<uint32_t>(pcm.size() * sizeof(int16_t));
    constexpr uint16_t kBits = 16;
    const uint16_t blockAlign = static_cast<uint16_t>(channels * (kBits / 8));
    const uint32_t byteRate = static_cast<uint32_t>(rate) * blockAlign;

    auto u32 = [&file](uint32_t v) { file.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [&file](uint16_t v) { file.write(reinterpret_cast<const char*>(&v), 2); };

    file.write("RIFF", 4);
    u32(36 + dataBytes);
    file.write("WAVE", 4);
    file.write("fmt ", 4);
    u32(16);
    u16(1); // PCM sin comprimir
    u16(static_cast<uint16_t>(channels));
    u32(static_cast<uint32_t>(rate));
    u32(byteRate);
    u16(blockAlign);
    u16(kBits);
    file.write("data", 4);
    u32(dataBytes);
    file.write(reinterpret_cast<const char*>(pcm.data()), static_cast<std::streamsize>(dataBytes));
    return file.good();
}

// El pico absoluto de un bloque mezclado.
float Peak(const std::vector<float>& buffer) {
    float peak = 0.0f;
    for (float v : buffer) peak = std::fabs(v) > peak ? std::fabs(v) : peak;
    return peak;
}

// El pico entre dos cuadros. Hace falta mirar por tramos y no muestra a
// muestra: un seno pasa por cero cuarenta veces en un bloque, asi que "esta
// muestra vale cero" no dice nada sobre si hay sonido.
float PeakRange(const std::vector<float>& buffer, int firstFrame, int lastFrame, int channel = 0) {
    float peak = 0.0f;
    const int frames = static_cast<int>(buffer.size() / 2);
    for (int i = std::max(0, firstFrame); i < lastFrame && i < frames; ++i) {
        const float v = std::fabs(buffer[static_cast<size_t>(i) * 2 + static_cast<size_t>(channel)]);
        peak = v > peak ? v : peak;
    }
    return peak;
}

} // namespace

class AudioCheck : public IScript {
public:
    void OnStart() override {
        // El dispositivo entero es de esta prueba mientras dura: la primera
        // cosa que comprueba es que NO hay ninguna pista sonando, y el motor
        // tiene un solo hueco - con la musica del juego puesta, eso es falso.
        // Ver Services/Music.h.
        anomaly::Music::Hold();
        m_teniaAudio = true;
        FabricarArchivos();
        MezcladorSinDispositivo();
        StreamingSinDispositivo();
        FormatosComprimidos();
        StartCoroutine(RelojDePista(), gameObject);
    }

    void OnUpdate(float) override {
        // La ventana empieza en el frame 10, no en el 1.
        //
        // El delta de un frame es el tiempo que paso ANTES de el, y el del
        // primero cubre todo el arranque - cargar 73 mallas, compilar
        // shaders, dibujar el atlas de sombras. Ese tiempo transcurrio antes
        // de que este reloj de pared empezara a contar, asi que sumarlo
        // compara dos ventanas distintas.
        //
        // Esa confusion costo media hora: la suma daba el doble que la pared
        // y parecia que el reloj del motor corria rapido. No corria; la
        // prueba estaba mal planteada.
        ++m_frames;
        if (m_frames < 10) return;
        if (m_frames == 10) {
            m_wallStart = std::chrono::steady_clock::now();
            return;
        }
        m_rawSum += GameTime::RawDelta();
        m_clampedSum += GameTime::Delta();
        ++m_measured;
    }

    // Devolver el audio, una sola vez.
    //
    // Tambien desde OnDestroy: si alguien para el Play a mitad de la secuencia,
    // esta corrutina no llega a su final y la retencion quedaria puesta para el
    // siguiente Play - el estado de los servicios vive en el proceso, no en la
    // partida. El sintoma seria un juego mudo sin un solo error.
    void SoltarAudio() {
        if (!m_teniaAudio) return;
        m_teniaAudio = false;
        anomaly::Music::Release();
    }

    void OnDestroy() override {
        SoltarAudio();
        BorrarArchivos();

        const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_wallStart).count();
        // El delta CRUDO tiene que sumar el tiempo de pared. Si no, el reloj
        // del juego corre a otra velocidad que el mundo, y todo lo que mide
        // tiempo - esperas, tweens, sincronizacion con musica - se desvia.
        Check(L"el delta crudo suma el tiempo real",
              m_rawSum > wall * 0.95 && m_rawSum < wall * 1.05,
              L"crudo=" + Num(m_rawSum) + L" s, recortado=" + Num(m_clampedSum) + L" s, pared=" + Num(wall) +
                  L" s, en " + std::to_wstring(m_measured) + L" frames (los 10 primeros no cuentan)");

        Check(L"todo termino", m_terminado,
              m_terminado ? L"la secuencia llego al final" : L"la secuencia quedo a medias");
    }

private:
    // --- El mezclador, sin tocar el dispositivo --------------------------
    void MezcladorSinDispositivo() {
        const int rate = 44100;
        const int block = 1024;
        std::vector<float> out(static_cast<size_t>(block) * 2);

        // 1. Decibelios: 0 dB no toca, -6 dB es la mitad (en amplitud),
        //    -60 dB es silencio EXACTO y no un numero muy chico.
        Check(L"0 dB no toca la senal", std::fabs(DecibelsToGain(0.0f) - 1.0f) < 0.0001f,
              L"ganancia=" + Num(DecibelsToGain(0.0f), 4));
        Check(L"-6 dB es media amplitud", std::fabs(DecibelsToGain(-6.0f) - 0.5f) < 0.01f,
              L"ganancia=" + Num(DecibelsToGain(-6.0f), 4) + L" (esperado ~0.5)");
        Check(L"-60 dB es silencio exacto", DecibelsToGain(-60.0f) == 0.0f,
              L"ganancia=" + Num(DecibelsToGain(-60.0f), 4));

        // 2. Un tono al 50% sale al 50%.
        {
            AudioMixer mixer(rate);
            mixer.Play(Tone(1.0f, 440.0f, 0.5f), AudioBus::Sfx, 1.0f);
            mixer.Render(out.data(), block);
            const float peak = Peak(out);
            Check(L"un tono sale con su amplitud", peak > 0.45f && peak < 0.55f,
                  L"pico=" + Num(peak, 3) + L" (esperado ~0.5)");
        }

        // 3. El bus baja el sonido, y el Master baja TODO. Es lo unico que un
        //    bus tiene que hacer, y si no se multiplican en cadena, bajar la
        //    musica no baja la musica.
        {
            AudioMixer mixer(rate);
            mixer.SetBusGain(AudioBus::Sfx, 0.5f);
            mixer.SetBusGain(AudioBus::Master, 0.5f);
            mixer.Play(Tone(1.0f, 440.0f, 0.8f), AudioBus::Sfx, 1.0f);
            mixer.Render(out.data(), block);
            const float peak = Peak(out);
            Check(L"los buses se multiplican en cadena", peak > 0.17f && peak < 0.23f,
                  L"pico=" + Num(peak, 3) + L" (0.8 x 0.5 x 0.5 = 0.2)");
        }

        // 4. Un sonido mas corto que el bloque termina DENTRO del bloque, y
        //    lo que sigue es silencio - no se repite ni deja basura.
        {
            AudioMixer mixer(rate);
            const int shortFrames = 200;
            mixer.Play(Tone(static_cast<float>(shortFrames) / rate, 440.0f, 0.8f), AudioBus::Sfx, 1.0f);
            mixer.Render(out.data(), block);

            float tail = 0.0f;
            for (int i = shortFrames + 4; i < block; ++i) {
                tail = std::fabs(out[static_cast<size_t>(i) * 2]) > tail ? std::fabs(out[static_cast<size_t>(i) * 2]) : tail;
            }
            Check(L"un sonido corto termina y calla", tail < 0.0001f, L"cola=" + Num(tail, 5));
        }

        // 5. En pausa, silencio Y la voz no avanza. Lo segundo es lo que hace
        //    que una cinematica pausada espere en el mismo compas.
        {
            AudioMixer mixer(rate);
            const VoiceId voice = mixer.Play(Tone(2.0f, 440.0f, 0.8f), AudioBus::Music, 1.0f);
            mixer.Render(out.data(), block);
            const int64_t before = mixer.VoiceFrame(voice);

            mixer.SetPaused(true);
            mixer.Render(out.data(), block);
            const float peak = Peak(out);
            const int64_t after = mixer.VoiceFrame(voice);

            Check(L"en pausa: silencio y sin avanzar", peak == 0.0f && after == before,
                  L"pico=" + Num(peak, 4) + L", cuadro " + std::to_wstring(before) + L" -> " +
                      std::to_wstring(after));
        }

        // 6. Un id de una voz que ya termino no puede parar a la siguiente
        //    que ocupe su ranura. Es el fallo clasico de identificar por
        //    indice, y se nota mucho despues, cuando un sonido se corta solo.
        {
            AudioMixer mixer(rate);
            const VoiceId old = mixer.Play(Tone(0.001f, 440.0f, 0.8f), AudioBus::Sfx, 1.0f);
            mixer.Render(out.data(), block); // la corta: dura menos que el bloque
            const VoiceId nuevo = mixer.Play(Tone(2.0f, 880.0f, 0.8f), AudioBus::Sfx, 1.0f);

            mixer.Stop(old); // no tiene que hacer nada
            mixer.Render(out.data(), block);
            Check(L"un id viejo no para un sonido nuevo",
                  old != nuevo && mixer.Playing(nuevo) && Peak(out) > 0.5f,
                  L"viejo=" + std::to_wstring(old) + L" nuevo=" + std::to_wstring(nuevo) + L", pico=" +
                      Num(Peak(out), 3));
        }
    }

    // --- Los archivos que la prueba se fabrica ---------------------------
    void FabricarArchivos() {
        namespace fs = std::filesystem;
        std::error_code ec;
        const fs::path dir = fs::temp_directory_path(ec);

        m_wavCorto = (dir / L"strace_audiocheck_corto.wav").wstring();
        m_wavBucle = (dir / L"strace_audiocheck_bucle.wav").wstring();
        m_wavBajo = (dir / L"strace_audiocheck_22k.wav").wstring();
        m_wavLargo = (dir / L"strace_audiocheck_largo.wav").wstring();

        // Todos cortos menos el ultimo, y a proposito: mientras lo que se pida
        // quepa en el cuarto de segundo que se decodifica al abrir, la prueba no
        // depende del hilo decodificador y da lo mismo en cada corrida.
        const float corto = static_cast<float>(kCortoSeconds);
        const float bucle = static_cast<float>(kBucleSeconds);
        m_mp3 = (dir / L"strace_audiocheck.mp3").wstring();
        m_ogg = (dir / L"strace_audiocheck.ogg").wstring();

        m_archivosOk = WriteWav(m_wavCorto, TonePcm(corto, 440.0f, 0.5f, 44100), 44100, 1) &&
                       WriteWav(m_wavBucle, TonePcm(bucle, 440.0f, 0.5f, 44100), 44100, 1) &&
                       WriteWav(m_wavBajo, TonePcm(bucle, 440.0f, 0.5f, 22050), 22050, 1) &&
                       WriteWav(m_wavLargo, TonePcm(2.0f, 220.0f, 0.5f, 44100), 44100, 1) &&
                       WriteBytes(m_mp3, FromBase64(kTonoMp3)) &&
                       WriteBytes(m_ogg, FromBase64(kTonoOgg));
    }

    void BorrarArchivos() {
        namespace fs = std::filesystem;
        std::error_code ec;
        for (const std::wstring& path : {m_wavCorto, m_wavBucle, m_wavBajo, m_wavLargo, m_mp3, m_ogg}) {
            if (!path.empty()) fs::remove(fs::path(path), ec);
        }
    }

    // --- El streaming, sin tocar el dispositivo --------------------------
    void StreamingSinDispositivo() {
        if (!m_archivosOk) {
            Check(L"se pudieron fabricar los .wav de prueba", false,
                  L"no se pudo escribir en el directorio temporal; el streaming no se puede comprobar");
            return;
        }

        const int rate = 44100;
        const int block = 4096;
        std::vector<float> out(static_cast<size_t>(block) * 2);

        // 1. Abrir dice la verdad sobre el archivo.
        {
            AudioStreamPtr stream = AudioService::OpenStream(m_wavCorto);
            Check(L"un .wav se abre en streaming", stream != nullptr,
                  stream ? L"abierto" : L"OpenStream devolvio nullptr - mirar el log");
            if (stream) {
                Check(L"el stream declara la duracion del archivo",
                      std::fabs(stream->Duration() - kCortoSeconds) < 0.001,
                      L"duracion=" + Num(stream->Duration(), 4) + L" s (esperado " + Num(kCortoSeconds, 4) + L")");
            }
        }

        // 2. Un stream suena con su amplitud y avanza el contador de cuadros -
        //    que es el mismo contador del que sale el reloj de pista.
        {
            AudioStreamPtr stream = AudioService::OpenStream(m_wavCorto);
            AudioMixer mixer(rate);
            const VoiceId voice = mixer.PlayStream(stream, AudioBus::Music, 1.0f);

            mixer.Render(out.data(), block);
            const float peak = Peak(out);
            const int64_t frame = mixer.VoiceFrame(voice);

            Check(L"un stream sale con su amplitud", peak > 0.45f && peak < 0.55f,
                  L"pico=" + Num(peak, 3) + L" (esperado ~0.5)");
            Check(L"un stream avanza el contador de cuadros", frame == block,
                  L"cuadro=" + std::to_wstring(frame) + L" de " + std::to_wstring(block) + L" pedidos");
        }

        // 3. Se acaba DONDE se acaba el archivo, y lo que sigue es silencio.
        //    Es el camino que hace saltar track_finished, y el que se rompe si
        //    alguien confunde "falta de datos" con "fin del archivo".
        {
            AudioStreamPtr stream = AudioService::OpenStream(m_wavCorto);
            AudioMixer mixer(rate);
            const VoiceId voice = mixer.PlayStream(stream, AudioBus::Music, 1.0f);

            const int totalFrames = static_cast<int>(kCortoSeconds * rate); // 4410
            mixer.Render(out.data(), block);                                // 4096: todavia suena
            const bool sonabaAntes = mixer.Playing(voice);

            mixer.Render(out.data(), block); // los 314 que quedan, y se termina
            const int restantes = totalFrames - block;
            const float cola = PeakRange(out, restantes + 4, block);

            Check(L"un stream termina donde termina el archivo", sonabaAntes && !mixer.Playing(voice),
                  L"a los " + std::to_wstring(block) + L" cuadros sonaba=" + std::wstring(sonabaAntes ? L"si" : L"no") +
                      L", a los " + std::to_wstring(block * 2) + L" sonaba=" +
                      std::wstring(mixer.Playing(voice) ? L"si" : L"no") + L" (el archivo tiene " +
                      std::to_wstring(totalFrames) + L")");
            Check(L"despues del final de un stream hay silencio", cola < 0.0001f, L"cola=" + Num(cola, 5));
        }

        // 4. En bucle no se termina NUNCA, y la vuelta no deja hueco. El
        //    archivo dura 2205 cuadros y se piden 4096: si el bucle no
        //    funcionara, la segunda mitad seria silencio.
        {
            AudioStreamPtr stream = AudioService::OpenStream(m_wavBucle, true);
            AudioMixer mixer(rate);
            const VoiceId voice = mixer.PlayStream(stream, AudioBus::Music, 1.0f);

            mixer.Render(out.data(), block);
            const int loopFrames = static_cast<int>(kBucleSeconds * rate); // 2205
            const float despuesDeLaVuelta = PeakRange(out, loopFrames + 64, block);

            Check(L"un stream en bucle vuelve a empezar sin hueco",
                  mixer.Playing(voice) && despuesDeLaVuelta > 0.45f,
                  L"sigue sonando=" + std::wstring(mixer.Playing(voice) ? L"si" : L"no") + L", pico tras la vuelta=" +
                      Num(despuesDeLaVuelta, 3) + L" (esperado ~0.5)");
        }

        // 5. Un archivo a otra frecuencia se convierte, y sale el DOBLE de
        //    largo. Sin esto, un mp3 a 48000 sonaria un 9% agudo y rapido.
        {
            AudioStreamPtr stream = AudioService::OpenStream(m_wavBajo);
            Check(L"un archivo a otra frecuencia se abre", stream != nullptr,
                  stream ? L"22050 Hz -> " + std::to_wstring(stream->SampleRate()) + L" Hz" : L"nullptr");

            if (stream) {
                AudioMixer mixer(rate);
                const VoiceId voice = mixer.PlayStream(stream, AudioBus::Music, 1.0f);

                mixer.Render(out.data(), block);
                const int64_t frame = mixer.VoiceFrame(voice);
                const int esperado = static_cast<int>(kBucleSeconds * 22050) * 2; // 1102 * 2

                // La voz ya termino, asi que VoiceFrame da -1: lo que se mide es
                // cuanto sonido salio, no donde quedo.
                const float hasta = PeakRange(out, 0, esperado - 8);
                const float despues = PeakRange(out, esperado + 8, block);

                Check(L"remuestrear un archivo lo alarga a la frecuencia del mezclador",
                      !mixer.Playing(voice) && hasta > 0.45f && despues < 0.0001f,
                      L"senal hasta el cuadro " + std::to_wstring(esperado) + L" (pico " + Num(hasta, 3) +
                          L") y silencio despues (pico " + Num(despues, 5) + L"), cuadro final=" +
                          std::to_wstring(frame));
                Check(L"el remuestreo conserva la amplitud", hasta > 0.45f && hasta < 0.55f,
                      L"pico=" + Num(hasta, 3) + L" (esperado ~0.5)");
            }
        }

        // 6. Lo que no se puede abrir devuelve nullptr en vez de reventar. Las
        //    dos lineas de error que esto deja en el log son ESPERADAS.
        {
            Log::Info(L"[audio] las dos lineas de error que siguen las provoca la prueba a proposito");
            Check(L"un archivo que no existe no revienta",
                  AudioService::OpenStream(L"no_existe_de_ninguna_manera.wav") == nullptr, L"nullptr, como toca");
            Check(L"una extension que el motor no lee se rechaza",
                  AudioService::OpenStream(m_wavCorto + L".xyz") == nullptr, L"nullptr, como toca");
        }
    }

    // --- mp3 y ogg, decodificados de verdad ------------------------------
    //
    // Hasta aqui el streaming solo se probaba con .wav, o sea que dr_mp3 y
    // stb_vorbis estaban compilados pero nunca habian decodificado un byte. Y
    // "streaming OGG/MP3" esta en la especificacion de M3, no es un extra.
    //
    // Los dos archivos duran 0,12 s, muy por debajo del cuarto de segundo que
    // se decodifica al abrir, asi que esto sigue sin depender del hilo
    // decodificador y sale igual en cada corrida.
    void FormatosComprimidos() {
        if (!m_archivosOk) return; // ya lo avisa StreamingSinDispositivo

        const int rate = 44100;
        const int block = 4096;
        std::vector<float> out(static_cast<size_t>(block) * 2);

        // --- .mp3, mono -------------------------------------------------
        {
            AudioStreamPtr stream = AudioService::OpenStream(m_mp3);
            Check(L"un .mp3 se abre en streaming", stream != nullptr,
                  stream ? L"abierto, " + std::to_wstring(stream->SampleRate()) + L" Hz"
                         : L"nullptr - mirar el log");
            if (stream) {
                // Un mp3 sin cabecera de longitud no se puede medir sin
                // decodificarlo entero, y eso NO se hace al abrir: serian 8 MB
                // leidos para responder algo que el streaming no necesita. Que
                // conteste -1 es la respuesta correcta, y es ademas la razon
                // por la que TrackTime() no da la vuelta en una pista en bucle.
                Check(L"un .mp3 sin cabecera de longitud admite que no sabe cuanto dura",
                      stream->Duration() < 0.0,
                      L"Duration=" + Num(stream->Duration(), 3) + L" (esperado -1)");

                AudioMixer mixer(rate);
                const VoiceId voice = mixer.PlayStream(stream, AudioBus::Music, 1.0f);

                mixer.Render(out.data(), block);
                const float peak = Peak(out);
                const bool sonaba = mixer.Playing(voice);

                mixer.Render(out.data(), block); // 8192 en total

                Check(L"un .mp3 se decodifica y suena", peak > 0.3f && peak < 0.7f && sonaba,
                      L"pico=" + Num(peak, 3) + L" (la fuente va a 0.5; la perdida del codec lo mueve)");

                // Termina DENTRO de 8192 y no se comprueba una cuenta exacta a
                // proposito: el mp3 decodificado da mas cuadros que la fuente
                // - 6912 medidos para 5292 - por el retardo y el relleno del
                // codificador. Es normal, y es justo lo que haria pensar que
                // hay un fallo en el stream si no estuviera escrito aqui.
                Check(L"un .mp3 termina donde termina el archivo", !mixer.Playing(voice),
                      L"terminado dentro de " + std::to_wstring(block * 2) + L" cuadros");
            }
        }

        // --- .ogg, estereo ----------------------------------------------
        {
            AudioStreamPtr stream = AudioService::OpenStream(m_ogg);
            Check(L"un .ogg se abre en streaming", stream != nullptr,
                  stream ? L"abierto, " + std::to_wstring(stream->SampleRate()) + L" Hz"
                         : L"nullptr - mirar el log");
            if (stream) {
                // Ogg SI sabe lo que dura, y por eso esta la pareja: los dos
                // formatos no se comportan igual y el motor tiene que vivir
                // con eso en vez de fingir que si.
                Check(L"un .ogg si sabe cuanto dura", std::fabs(stream->Duration() - 0.12) < 0.001,
                      L"Duration=" + Num(stream->Duration(), 4) + L" s (esperado 0.12)");

                AudioMixer mixer(rate);
                const VoiceId voice = mixer.PlayStream(stream, AudioBus::Music, 1.0f);
                mixer.Render(out.data(), block);

                // El fixture lleva 440 Hz a la izquierda y 660 a la derecha.
                // Que los DOS traigan senal comprueba el camino estereo
                // entero: la cuenta de stb_vorbis, que pide FLOATS y devuelve
                // CUADROS - confundirlo lee el doble de lo que cabe - y el
                // paso a estereo del stream. Con un mono, ninguna de las dos
                // cosas se distinguiria de estar mal.
                const float izq = PeakRange(out, 0, block, 0);
                const float der = PeakRange(out, 0, block, 1);
                Check(L"un .ogg estereo sale por los dos canales", izq > 0.3f && der > 0.3f,
                      L"izquierdo=" + Num(izq, 3) + L", derecho=" + Num(der, 3));

                mixer.Render(out.data(), block);
                const int totalFrames = 5292; // 0,12 s a 44100, exacto: ogg no rellena
                const float cola = PeakRange(out, totalFrames - block + 64, block, 0);
                Check(L"un .ogg entrega sus cuadros exactos y calla",
                      !mixer.Playing(voice) && cola < 0.0001f,
                      L"esperados " + std::to_wstring(totalFrames) + L" cuadros, cola=" + Num(cola, 5));
            }
        }
    }

    // --- El reloj de pista, con el dispositivo sonando --------------------
    Co RelojDePista() {
        // Sin dispositivo no hay nada que comprobar aqui, y decirlo es mejor
        // que dar una prueba por buena.
        if (!AudioService::Running()) {
            Check(L"hay dispositivo de audio", false, L"no hay salida: el reloj no se puede comprobar");
            m_terminado = true;
            SoltarAudio();
            co_return;
        }

        Check(L"sin pista, TrackTime avisa", !AudioService::TrackPlaying() && AudioService::TrackTime() < 0.0,
              L"TrackTime=" + Num(AudioService::TrackTime()));

        // Una pista de 4 segundos, inaudible (-60 dB es silencio exacto, asi
        // que la prueba no pita en los altavoces de nadie) pero sonando de
        // verdad: el reloj sale de los cuadros entregados, no del volumen.
        AudioService::PlayTrack(Tone(4.0f, 220.0f, 0.5f), -60.0f);
        Check(L"la pista arranca", AudioService::TrackPlaying(),
              L"TrackPlaying=" + std::wstring(AudioService::TrackPlaying() ? L"si" : L"no"));

        // GameTime tiene que haberse enterado: esto es lo que M2 estaba
        // esperando desde que se escribio WaitTrackTime.
        Check(L"GameTime ve el reloj de pista", GameTime::HasTrackTime(),
              L"HasTrackTime=" + std::wstring(GameTime::HasTrackTime() ? L"si" : L"no"));

        // El reloj avanza a tiempo real. Se compara contra el reloj de juego
        // porque son dos relojes independientes: si el de pista se derivara
        // del de juego, esta comprobacion no comprobaria nada.
        const double t0 = AudioService::TrackTime();
        const double game0 = GameTime::Elapsed();
        const uint64_t mixed0 = AudioService::Mixer().FramesRendered();
        const auto wall0 = std::chrono::steady_clock::now();
        co_await WaitSeconds(1.0f);
        const double avanzoPared =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - wall0).count();
        const double avanzoPista = AudioService::TrackTime() - t0;
        const double avanzoJuego = GameTime::Elapsed() - game0;
        const double avanzoMezcla =
            static_cast<double>(AudioService::Mixer().FramesRendered() - mixed0) / AudioService::Mixer().SampleRate();

        // Se miden las DOS cosas: cuanto entrego el mezclador en total y
        // cuanto avanzo la pista. Si las dos van cortas, el que no alimenta
        // es el backend; si solo va corta la pista, es el mezclador.
        // Se compara contra el reloj de PARED, no contra el de juego. El de
        // juego esta recortado (ver GameTime::MaxDelta), asi que un segundo
        // suyo no es un segundo del mundo - y el audio corre contra el
        // mundo. Comparar contra el recortado fue lo que hizo que esta
        // prueba fallara con el backend funcionando perfectamente.
        Check(L"la pista avanza a tiempo real",
              avanzoPista > avanzoPared * 0.9 && avanzoPista < avanzoPared * 1.1,
              L"pista +" + Num(avanzoPista) + L" s, mezcla +" + Num(avanzoMezcla) + L" s, pared +" +
                  Num(avanzoPared) + L" s, juego +" + Num(avanzoJuego) + L" s");

        // Y la prueba que cierra M2 con M3: esperar un segundo de la PISTA.
        const double objetivo = AudioService::TrackTime() + 0.5;
        co_await WaitTrackTime(objetivo);
        const double alDespertar = AudioService::TrackTime();
        Check(L"WaitTrackTime despierta en su segundo", alDespertar >= objetivo,
              L"esperaba " + Num(objetivo) + L", desperto en " + Num(alDespertar));

        AudioService::StopTrack();

        // --- La pista en STREAMING, con el dispositivo alimentandola ------
        //
        // Es la unica comprobacion que de verdad exige que el hilo
        // decodificador aguante el ritmo durante medio segundo. Si se queda
        // corto, el reloj de pista se para con la musica - a proposito, ver
        // AudioMixer::RenderStreamVoice - y esto falla, que es lo que tiene
        // que pasar.
        if (m_archivosOk) {
            AudioStreamPtr pista = AudioService::OpenStream(m_wavLargo);
            if (!pista) {
                Check(L"la pista en streaming se abre", false, L"OpenStream devolvio nullptr - mirar el log");
            } else {
                AudioService::PlayTrackStream(pista, -60.0f);
                Check(L"la pista en streaming arranca", AudioService::TrackPlaying(),
                      L"TrackPlaying=" + std::wstring(AudioService::TrackPlaying() ? L"si" : L"no"));

                // Esperar a que el reloj ECHE A ANDAR antes de medir. No es
                // aflojar la prueba para que pase: es medir lo que dice medir.
                //
                // TrackTime() resta la latencia de salida y se acota en cero,
                // asi que durante los primeros ~45 ms (XAudio2Backend: tres
                // bloques de 512 mas 10 ms de sistema) devuelve 0 mientras el
                // sonido YA esta saliendo. Leer t0 ahi dentro mete esa latencia
                // como un error fijo, y 45 ms sobre una ventana de 500 son un
                // 9% - justo al borde de la tolerancia, o sea una prueba que
                // falla o pasa segun el humor del planificador.
                //
                // Lo que se comprueba aqui es a que RITMO avanza el reloj de un
                // stream, no cuanto tarda en arrancar. Por eso se empieza a
                // contar cuando ya anda. La prueba equivalente de M3-a no lo
                // sufria solo porque mide sobre un segundo entero, donde el
                // mismo error queda en un 4,5%.
                for (int i = 0; i < 300 && AudioService::TrackTime() <= 0.0; ++i) {
                    co_await NextFrame();
                }

                const double t0 = AudioService::TrackTime();
                const auto wall0 = std::chrono::steady_clock::now();
                co_await WaitSeconds(0.5f);
                const double avanzoPared =
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - wall0).count();
                const double avanzoPista = AudioService::TrackTime() - t0;

                // El margen absorbe la cuantizacion del mezclador, que entrega
                // de 512 cuadros en 512 cuadros (11,6 ms): los dos extremos de
                // la ventana pueden caer dentro de un bloque. Lo que NO absorbe
                // es que el hilo decodificador no llegue, que es lo que esta
                // comprobacion existe para detectar - ahi el reloj se para con
                // la musica y el deficit es mucho mayor.
                Check(L"el reloj de pista funciona igual con un stream",
                      avanzoPista > avanzoPared * 0.9 && avanzoPista < avanzoPared * 1.1,
                      L"pista +" + Num(avanzoPista) + L" s, pared +" + Num(avanzoPared) + L" s (desde t=" +
                          Num(t0) + L" s de pista)");
                AudioService::StopTrack();
            }
        }

        // --- track_finished -----------------------------------------------
        m_pistaTerminadaConn = AudioService::TrackFinished().Connect([this] { ++m_pistaTerminadaCount; });

        // Parar a mano NO avisa. Se comprueba PRIMERO, con el contador todavia
        // a cero, porque es la mitad que se rompe sola: emitir en StopTrack es
        // lo facil de escribir por descuido, y convierte "cambiar de cancion"
        // en "la cancion termino".
        AudioService::PlayTrack(Tone(2.0f, 220.0f, 0.5f), -60.0f);
        co_await WaitSeconds(0.1f);
        AudioService::StopTrack();
        co_await WaitSeconds(0.2f);
        Check(L"parar la pista a mano no emite track_finished", m_pistaTerminadaCount == 0,
              L"emisiones=" + std::to_wstring(m_pistaTerminadaCount) + L" (esperado 0)");

        // Llegar al final SI avisa.
        AudioService::PlayTrack(Tone(0.3f, 220.0f, 0.5f), -60.0f);
        for (int i = 0; i < 300 && m_pistaTerminadaCount == 0; ++i) {
            co_await NextFrame();
        }
        Check(L"la pista avisa cuando llega a su final", m_pistaTerminadaCount == 1,
              L"emisiones=" + std::to_wstring(m_pistaTerminadaCount) + L" (esperado 1)");
        Check(L"al terminar no queda pista sonando", !AudioService::TrackPlaying(),
              L"TrackPlaying=" + std::wstring(AudioService::TrackPlaying() ? L"si" : L"no") + L", TrackTime=" +
                  Num(AudioService::TrackTime()));

        // --- Fundidos ------------------------------------------------------
        //
        // Se mide contra GameTime::Elapsed() y no contra el reloj de pared, y
        // es lo correcto: un tween avanza con GameTime::Delta(), o sea con el
        // tiempo RECORTADO. Comparar un fundido contra el mundo seria el error
        // simetrico al que hizo fallar la prueba del reloj de pista.
        AudioService::SetBusVolumeDb(AudioBus::Music, 0.0f);

        const double fadeInicio = GameTime::Elapsed();
        co_await AudioService::FadeBus(AudioBus::Music, -20.0f, 0.3f);
        const double fadeDuro = GameTime::Elapsed() - fadeInicio;

        Check(L"un fundido llega a su valor", std::fabs(AudioService::BusVolumeDb(AudioBus::Music) + 20.0f) < 0.01f,
              L"bus=" + Num(AudioService::BusVolumeDb(AudioBus::Music)) + L" dB (esperado -20)");
        Check(L"un fundido dura lo que dice", fadeDuro > 0.25 && fadeDuro < 0.45,
              L"duro " + Num(fadeDuro) + L" s (pedidos 0.3)");

        // Un frame mas antes de mirar el MEZCLADOR, y no es un parche para que
        // pase: el empuje de dB a ganancia lineal lo hace AudioService::Update(),
        // que el host llama DESPUES de los scripts. Lo que el tween escribio en
        // este frame llega al mezclador al final de este mismo frame - o sea
        // despues de esta corrutina, que corre dentro de los scripts.
        co_await NextFrame();
        const float gainEsperada = DecibelsToGain(-20.0f);
        const float gainReal = AudioService::Mixer().BusGain(AudioBus::Music);
        Check(L"el fundido llega hasta la ganancia del mezclador", std::fabs(gainReal - gainEsperada) < 0.001f,
              L"ganancia=" + Num(gainReal, 4) + L" (esperado " + Num(gainEsperada, 4) + L")");

        // Y pasa por el medio. Sin esto, un tween que saltara directo al final
        // seria indistinguible de un SetBusVolumeDb mirando solo el resultado.
        AudioService::SetBusVolumeDb(AudioBus::Music, 0.0f);
        StartCoroutine(AudioService::FadeBus(AudioBus::Music, -40.0f, 0.4f), gameObject);
        co_await WaitSeconds(0.2f);
        const float medio = AudioService::BusVolumeDb(AudioBus::Music);
        Check(L"un fundido pasa por el medio", medio < -2.0f && medio > -38.0f,
              L"a mitad de camino=" + Num(medio) + L" dB (va de 0 a -40)");
        co_await WaitSeconds(0.4f);

        // --- duck_track, con dos solapados ---------------------------------
        //
        // Solapados a proposito: es el caso que esta funcion existe para
        // aguantar. Si cada duck capturara el nivel al que volver, el segundo
        // leeria la musica ya agachada y la dejaria ahi para siempre.
        AudioService::SetBusVolumeDb(AudioBus::Music, -6.0f);
        StartCoroutine(AudioService::DuckTrack(-24.0f, 0.3f, 0.05f), gameObject);
        co_await WaitSeconds(0.15f);
        const float agachado = AudioService::BusVolumeDb(AudioBus::Music);

        StartCoroutine(AudioService::DuckTrack(-24.0f, 0.3f, 0.05f), gameObject);
        co_await WaitSeconds(0.9f);
        const float devuelto = AudioService::BusVolumeDb(AudioBus::Music);

        Check(L"el duck baja la musica", agachado < -20.0f, L"bus=" + Num(agachado) + L" dB (pedido -24)");
        Check(L"dos duck solapados devuelven la musica a su nivel", std::fabs(devuelto + 6.0f) < 0.1f,
              L"bus=" + Num(devuelto) + L" dB (esperado -6, el nivel de antes del primer duck)");

        // El bus se deja como estaba: una prueba que se va dejando el volumen
        // donde le convino es una prueba que rompe la siguiente.
        AudioService::SetBusVolumeDb(AudioBus::Music, 0.0f);

        // Y se devuelve el audio, que es lo que deja entrar a la musica del
        // juego. Sin esto el fondo queda anotado y no vuelve nunca.
        SoltarAudio();

        m_terminado = true;
        Log::Info(L"[audio] secuencia completa");
    }

    // Los largos de los archivos de prueba. Estan aqui y no repartidos por el
    // codigo porque cada comprobacion cuenta cuadros contra ellos, y un numero
    // que aparece en dos sitios es un numero que un dia solo se cambia en uno.
    static constexpr double kCortoSeconds = 0.1;  // 4410 cuadros a 44100
    static constexpr double kBucleSeconds = 0.05; // 2205 a 44100, 1102 a 22050

    bool m_terminado = false;
    bool m_teniaAudio = false;
    int m_frames = 0;
    int m_measured = 0;
    double m_rawSum = 0.0;
    double m_clampedSum = 0.0;
    std::chrono::steady_clock::time_point m_wallStart{};

    bool m_archivosOk = false;
    std::wstring m_wavCorto;
    std::wstring m_wavBucle;
    std::wstring m_wavBajo;
    std::wstring m_wavLargo;
    std::wstring m_mp3;
    std::wstring m_ogg;

    // La conexion se GUARDA, que es lo que la mantiene viva: una
    // ScopedConnection tirada al suelo se desconecta en el acto (ver Signal.h).
    ScopedConnection m_pistaTerminadaConn;
    int m_pistaTerminadaCount = 0;
};

AN0NALY_REGISTER_CHECK(AudioCheck)

#include "Sfx.h"

#include "../Synth/SfxSynth.h"

#include "Engine/Audio/AudioClip.h"
#include "Engine/Audio/AudioService.h"
#include "Engine/Diagnostics/Log.h"
#include "Engine/Text.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <thread>
#include <tuple>
#include <vector>

using namespace strace;

namespace anomaly {

namespace {

using Clock = std::chrono::steady_clock;

// Cuanto puede esperar un sonido pedido antes de estar listo. Ver Sfx.h.
constexpr double kLateLimit = 1.5;

struct Pending {
    std::string name;
    float volumeDb = 0.0f;
    float pitch = 1.0f;
    Clock::time_point asked;
};

struct State {
    // Lo que el hilo produce, y el candado que lo protege. El hilo solo
    // ESCRIBE aqui al terminar cada grupo; el juego lo mueve a `clips` en
    // Update. Asi el candado se toma dos veces por partida, no por sonido.
    std::mutex mutex;
    synth::Bank finished;
    std::atomic<bool> uiDone{false};
    std::atomic<bool> roomDone{false};

    std::thread worker;

    // Del lado del juego (solo el hilo principal).
    std::map<std::string, std::vector<AudioClipPtr>> clips;
    // Variante con tono: (nombre, variante, tono en centesimas).
    std::map<std::tuple<std::string, size_t, int>, AudioClipPtr> pitched;
    std::vector<Pending> pending;
    std::set<std::string> warned;
    std::vector<VoiceId> loops;
    std::mt19937 pick{4211};

    int played = 0;
    int dropped = 0;
    std::string last;
};

State& Get() {
    static State state;
    return state;
}

// EL CLIP LO ARMA EL MOTOR, NO ESTE DLL, y no es un detalle.
//
// La primera version hacia `std::make_shared<AudioClip>()` aqui mismo. Funciona
// - hasta cerrar el Editor: el bloque de control de un `shared_ptr` lleva el
// destructor del que lo creo, o sea codigo de Scripts.dll, y el mezclador suelta
// sus voces en `AudioService::Stop`, DESPUES de que el host descargo el DLL. Un
// efecto largo que siguiera sonando (la explosion dura nueve segundos) o un
// zumbido en bucle bastaba para que el ultimo `Release` saltara a codigo que ya
// no existe. Se vio asi: fallo de acceso en `AudioMixer::Voice::~Voice` al
// cerrar, con 0xC000DEAD.
//
// `MakeClipFromPcm16` crea el `shared_ptr` dentro de EngineCore, que vive hasta
// el final. Pasar por 16 bits es ademas lo que hacia el original (`_wav`
// empaqueta a `encode_s16`).
AudioClipPtr ToClip(const std::vector<float>& samples) {
    std::vector<int16_t> pcm(samples.size());
    for (size_t i = 0; i < samples.size(); ++i) {
        const float v = std::clamp(samples[i], -1.0f, 1.0f);
        pcm[i] = static_cast<int16_t>(std::lround(v * 32767.0f));
    }
    return MakeClipFromPcm16(pcm.data(), pcm.size(), 1, synth::kSampleRate);
}

bool Known(const std::string& name) {
    for (const auto& n : synth::UiNames()) {
        if (n == name) return true;
    }
    for (const auto& n : synth::RoomNames()) {
        if (n == name) return true;
    }
    return false;
}

void Absorb() {
    State& s = Get();
    synth::Bank done;
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        if (s.finished.empty()) return;
        done.swap(s.finished);
    }
    for (auto& [name, variants] : done) {
        std::vector<AudioClipPtr> list;
        for (const synth::Sound& sound : variants) list.push_back(ToClip(sound.samples));
        s.clips[name] = std::move(list);
    }
}

AudioClipPtr ClipFor(const std::string& name, float pitch) {
    State& s = Get();
    auto it = s.clips.find(name);
    if (it == s.clips.end() || it->second.empty()) return nullptr;
    const size_t variant =
        it->second.size() == 1 ? 0 : std::uniform_int_distribution<size_t>(0, it->second.size() - 1)(s.pick);
    const int key = static_cast<int>(std::lround(pitch * 100.0f));
    if (key == 100 || key <= 0) return it->second[variant];
    const auto pk = std::make_tuple(name, variant, key);
    auto found = s.pitched.find(pk);
    if (found != s.pitched.end()) return found->second;
    AudioClipPtr clip = ToClip(synth::Resample(it->second[variant]->samples, key / 100.0f));
    s.pitched[pk] = clip;
    return clip;
}

void Sound(const std::string& name, float volumeDb, float pitch) {
    State& s = Get();
    AudioClipPtr clip = ClipFor(name, pitch);
    if (!clip) return;
    AudioService::PlaySfx(clip, volumeDb);
    ++s.played;
    s.last = name;
}

} // namespace

void Sfx::Install() {
    State& s = Get();
    s.pending.clear();
    s.played = 0;
    s.dropped = 0;
    s.last.clear();
    // Ya calculados en una partida anterior, o calculandose: no se vuelve a
    // empezar. El banco no depende de nada de la partida.
    if (s.worker.joinable() || (s.uiDone && s.roomDone)) return;

    auto synthesize = [] {
        State& st = Get();
        const Clock::time_point t0 = Clock::now();
        synth::Bank ui = synth::BuildUi();
        {
            std::lock_guard<std::mutex> lock(st.mutex);
            for (auto& [k, v] : ui) st.finished[k] = std::move(v);
        }
        st.uiDone = true;
        const double uiMs = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
        synth::Bank room = synth::BuildRoom();
        {
            std::lock_guard<std::mutex> lock(st.mutex);
            for (auto& [k, v] : room) st.finished[k] = std::move(v);
        }
        st.roomDone = true;
        const double allMs = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
        // Log::Info es seguro desde otro hilo (el log tiene su propio candado).
        Log::Info(L"[sfx] sintetizados: CRT y menu en " + std::to_wstring(static_cast<int>(uiMs)) +
                  L" ms, todo en " + std::to_wstring(static_cast<int>(allMs)) + L" ms");
    };
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    // EN WEB NO HAY HILOS (ver docs/web.md del motor): crear uno lanza una
    // excepcion que nadie atrapa y el juego se detiene en la pagina - fue lo
    // primero que paso al abrir AN0MALY en un navegador. Se sintetiza aqui, en
    // el hilo principal: Install corre durante la carga, detras de la tarjeta
    // de arranque, asi que ese segundo no se ve. Update y los pedidos no cambian:
    // encuentran el banco ya lleno.
    synthesize();
#else
    s.worker = std::thread(synthesize);
#endif
}

void Sfx::Update() {
    State& s = Get();
    Absorb();
    if (s.worker.joinable() && s.uiDone && s.roomDone) s.worker.join();
    if (s.pending.empty()) return;

    const Clock::time_point now = Clock::now();
    std::vector<Pending> still;
    for (Pending& p : s.pending) {
        if (s.clips.count(p.name)) {
            Sound(p.name, p.volumeDb, p.pitch);
            continue;
        }
        const double waited = std::chrono::duration<double>(now - p.asked).count();
        if (waited > kLateLimit) {
            ++s.dropped;
            Log::Warn(L"[sfx] '" + Utf8ToWide(p.name) + L"' se descarta: llevaba " + std::to_wstring(waited) +
                      L" s esperando a que el sintetizador terminara");
            continue;
        }
        still.push_back(std::move(p));
    }
    s.pending.swap(still);
}

void Sfx::Shutdown() {
    State& s = Get();
    for (VoiceId v : s.loops) AudioService::Stop(v);
    s.loops.clear();
    s.pending.clear();
    if (s.worker.joinable()) s.worker.join();
    Absorb();
    // Los clips se quedan: los vuelve a usar la proxima partida. Las voces que
    // todavia los esten sonando tienen su propia referencia (shared_ptr), asi
    // que soltarlos aqui tampoco romperia nada.
}

void Sfx::Play(const std::string& name, float volumeDb, float pitch) {
    State& s = Get();
    if (s.clips.count(name)) {
        Sound(name, volumeDb, pitch);
        return;
    }
    if (!Known(name)) {
        ++s.dropped;
        if (s.warned.insert(name).second) Log::Warn(L"[sfx] sonido desconocido: '" + Utf8ToWide(name) + L"'");
        return;
    }
    s.pending.push_back({name, volumeDb, pitch, Clock::now()});
}

VoiceId Sfx::Loop(const std::string& name, float volumeDb) {
    State& s = Get();
    AudioClipPtr clip = ClipFor(name, 1.0f);
    if (!clip) return kInvalidVoice;
    const VoiceId v = AudioService::PlaySfx(clip, volumeDb, true);
    if (v != kInvalidVoice) s.loops.push_back(v);
    ++s.played;
    s.last = name;
    return v;
}

void Sfx::Stop(VoiceId voice) {
    if (voice == kInvalidVoice) return;
    State& s = Get();
    AudioService::Stop(voice);
    for (size_t i = 0; i < s.loops.size(); ++i) {
        if (s.loops[i] == voice) {
            s.loops.erase(s.loops.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    }
}

bool Sfx::Ready(const std::string& name) { return Get().clips.count(name) != 0; }

bool Sfx::AllReady() {
    const State& s = Get();
    return s.clips.size() == synth::UiNames().size() + synth::RoomNames().size();
}

float Sfx::Rand(float lo, float hi) {
    return std::uniform_real_distribution<float>(lo, hi)(Get().pick);
}

int Sfx::PlayedCount() { return Get().played; }
int Sfx::DroppedCount() { return Get().dropped; }
const std::string& Sfx::LastPlayed() { return Get().last; }

} // namespace anomaly

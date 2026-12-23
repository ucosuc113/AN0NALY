#include "SfxFile.h"

#include "Engine/Audio/AudioClip.h"
#include "Engine/Audio/AudioService.h"
#include "Engine/Diagnostics/Log.h"
#include "Engine/IO/FileSystem.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Text.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

using namespace strace;

namespace anomaly::sfxfile {

namespace {

constexpr const wchar_t* kFolder = L"Assets/Audio/Instalacion2/Fase1/";

struct Hand {
    const char* name;
    float trim;
};

constexpr Hand kHands[] = {
    {"palanca_sube", 3.0f},    {"palanca_baja", 4.0f},   {"perilla", 4.0f},      {"cuchilla_cierra", 2.0f}, {"cuchilla_abre", 3.0f},
    {"interruptor_on", 5.0f},  {"interruptor_off", 4.0f}, {"boton_pulsa", 5.0f}, {"valvula_abre", 2.0f},    {"valvula_cierra", -3.0f},
    {"volante_giro", 1.0f},    {"tapa_levanta", 2.0f},   {"corredera", 1.0f},
    {"crujido_termico_a", -3.0f}, {"crujido_termico_b", -4.0f}, {"crujido_termico_c", -4.0f}, {"luz_tablero", -3.0f},
};
constexpr Hand kTrims[] = {
    {"bomba_rotativa_arranca", -14.0f}, {"bomba_rotativa_loop", -3.0f},   {"bomba_rotativa_para", -15.0f}, {"bomba_turbo_arranca", -7.0f},
    {"bomba_turbo_loop", 1.0f},       {"compresor_loop", -5.0f},        {"helio_flujo_loop", -5.0f},     {"red_zumbido_loop", 0.0f},
    {"grupo_loop", -3.0f},             {"maquina_enciende", -2.0f},      {"maquina_zumbido_loop", -2.0f}, {"vacio_ok", 1.0f},
    {"fase_lista", 2.0f},
};
constexpr double kTakeRate[3] = {1.0, 0.972, 1.021};
constexpr float kTakeDb[3] = {0.0f, -0.9f, -0.4f};

struct Takes {
    AudioClipPtr clip[3];
    int next = 0;
};

struct Bank {
    std::unordered_map<std::string, AudioClipPtr> clips;
    std::unordered_map<std::string, Takes> takes;
    int missing = 0;
};

Bank& Get() {
    static Bank bank;
    return bank;
}

uint32_t U32(const std::string& b, size_t at) {
    uint32_t v = 0;
    std::memcpy(&v, b.data() + at, 4);
    return v;
}

uint16_t U16(const std::string& b, size_t at) {
    uint16_t v = 0;
    std::memcpy(&v, b.data() + at, 2);
    return v;
}

AudioClipPtr Decode(const std::string& bytes, double speed = 1.0) {
    if (bytes.size() < 44 || bytes.compare(0, 4, "RIFF") != 0 || bytes.compare(8, 4, "WAVE") != 0) return nullptr;
    int channels = 0;
    int rate = 0;
    int bits = 0;
    size_t at = 12;
    while (at + 8 <= bytes.size()) {
        const size_t size = U32(bytes, at + 4);
        const size_t body = at + 8;
        if (bytes.compare(at, 4, "fmt ") == 0 && body + 16 <= bytes.size()) {
            channels = U16(bytes, body + 2);
            rate = static_cast<int>(U32(bytes, body + 4));
            bits = U16(bytes, body + 14);
        } else if (bytes.compare(at, 4, "data") == 0) {
            if (bits != 16 || channels < 1 || rate < 8000) return nullptr;
            const size_t available = bytes.size() - body;
            const size_t length = size < available ? size : available;
            const size_t count = length / 2;
            std::vector<int16_t> pcm(count);
            std::memcpy(pcm.data(), bytes.data() + body, count * 2);
            if (speed == 1.0) return MakeClipFromPcm16(pcm.data(), count, channels, rate);
            const size_t lanes = static_cast<size_t>(channels);
            const size_t frames = count / lanes;
            const size_t kept = static_cast<size_t>(static_cast<double>(frames) / speed);
            if (frames < 2 || kept < 2) return MakeClipFromPcm16(pcm.data(), count, channels, rate);
            std::vector<int16_t> bent(kept * lanes);
            for (size_t i = 0; i < kept; ++i) {
                const double at_ = std::min(static_cast<double>(i) * speed, static_cast<double>(frames - 2));
                const size_t base = static_cast<size_t>(at_);
                const double part = at_ - static_cast<double>(base);
                for (size_t c = 0; c < lanes; ++c) {
                    const double a = pcm[base * lanes + c];
                    const double b = pcm[(base + 1) * lanes + c];
                    bent[i * lanes + c] = static_cast<int16_t>(a + (b - a) * part);
                }
            }
            return MakeClipFromPcm16(bent.data(), bent.size(), channels, rate);
        }
        at = body + size + (size & 1);
    }
    return nullptr;
}

std::wstring PathOf(const char* name) {
    std::wstring root = SceneService::ProjectRoot();
    if (!root.empty() && root.back() != L'/' && root.back() != L'\\') root += L'/';
    const wchar_t* folder = std::strchr(name, '/') ? L"Assets/Audio/Instalacion2/" : kFolder;
    return root + folder + Utf8ToWide(name) + L".wav";
}

AudioClipPtr Clip(const char* name) {
    Bank& bank = Get();
    const auto found = bank.clips.find(name);
    if (found != bank.clips.end()) return found->second;

    const std::wstring path = PathOf(name);

    AudioClipPtr clip;
    std::string bytes;
    if (FileSystem::ReadAll(path, bytes)) clip = Decode(bytes);
    if (!clip) {
        ++bank.missing;
        Log::Warn(L"[f1] sonido no cargado: " + path);
    }
    bank.clips[name] = clip;
    return clip;
}

const Hand* HandOf(const char* name) {
    for (const Hand& hand : kHands) {
        if (std::strcmp(hand.name, name) == 0) return &hand;
    }
    return nullptr;
}

float TrimOf(const char* name) {
    for (const Hand& trim : kTrims) {
        if (std::strcmp(trim.name, name) == 0) return trim.trim;
    }
    return 0.0f;
}

bool PlayHand(const char* name, float volumeDb) {
    const Hand* hand = HandOf(name);
    if (!hand) return false;
    AudioClipPtr first = Clip(name);
    if (!first) return true;
    Takes& takes = Get().takes[name];
    if (!takes.clip[0]) {
        takes.clip[0] = first;
        std::string bytes;
        const bool read = FileSystem::ReadAll(PathOf(name), bytes);
        for (int i = 1; i < 3; ++i) takes.clip[i] = read ? Decode(bytes, kTakeRate[i]) : first;
    }
    const int take = takes.next;
    takes.next = (take + 1) % 3;
    const AudioClipPtr& clip = takes.clip[take] ? takes.clip[take] : first;
    AudioService::PlaySfx(clip, volumeDb + hand->trim + kTakeDb[take]);
    return true;
}

}

void Play(const char* name, float volumeDb) {
    if (PlayHand(name, volumeDb)) return;
    if (AudioClipPtr clip = Clip(name)) AudioService::PlaySfx(clip, volumeDb + TrimOf(name));
}

VoiceId Start(const char* name, float volumeDb) {
    AudioClipPtr clip = Clip(name);
    return clip ? AudioService::PlaySfx(clip, volumeDb + TrimOf(name)) : kInvalidVoice;
}

void Load(const char* name) { Clip(name); }

VoiceId Loop(const char* name, float volumeDb, float fadeIn) {
    AudioClipPtr clip = Clip(name);
    if (!clip) return kInvalidVoice;
    const float goal = volumeDb + TrimOf(name);
    if (fadeIn <= 0.0f) return AudioService::PlaySfx(clip, goal, true);
    const VoiceId voice = AudioService::PlaySfx(clip, goal - 24.0f, true);
    if (voice != kInvalidVoice) AudioService::SetVoiceVolumeDb(voice, goal, fadeIn);
    return voice;
}

void Stop(VoiceId voice, float fadeOut) {
    if (voice != kInvalidVoice) AudioService::FadeOutVoice(voice, fadeOut);
}

void Volume(VoiceId voice, float volumeDb) {
    if (voice != kInvalidVoice) AudioService::SetVoiceVolumeDb(voice, volumeDb, 0.1f);
}

int Loaded() {
    int n = 0;
    for (const auto& entry : Get().clips) n += entry.second ? 1 : 0;
    return n;
}

int Missing() { return Get().missing; }

}
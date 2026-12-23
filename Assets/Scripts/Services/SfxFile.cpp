#include "SfxFile.h"

#include "Engine/Audio/AudioClip.h"
#include "Engine/Audio/AudioService.h"
#include "Engine/Diagnostics/Log.h"
#include "Engine/IO/FileSystem.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Text.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

using namespace strace;

namespace anomaly::sfxfile {

namespace {

constexpr const wchar_t* kFolder = L"Assets/Audio/Instalacion2/Fase1/";

struct Bank {
    std::unordered_map<std::string, AudioClipPtr> clips;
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

AudioClipPtr Decode(const std::string& bytes) {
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
            return MakeClipFromPcm16(pcm.data(), count, channels, rate);
        }
        at = body + size + (size & 1);
    }
    return nullptr;
}

AudioClipPtr Clip(const char* name) {
    Bank& bank = Get();
    const auto found = bank.clips.find(name);
    if (found != bank.clips.end()) return found->second;

    std::wstring root = SceneService::ProjectRoot();
    if (!root.empty() && root.back() != L'/' && root.back() != L'\\') root += L'/';
    const wchar_t* folder = std::strchr(name, '/') ? L"Assets/Audio/Instalacion2/" : kFolder;
    const std::wstring path = root + folder + Utf8ToWide(name) + L".wav";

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

}

void Play(const char* name, float volumeDb) {
    if (AudioClipPtr clip = Clip(name)) AudioService::PlaySfx(clip, volumeDb);
}

VoiceId Start(const char* name, float volumeDb) {
    AudioClipPtr clip = Clip(name);
    return clip ? AudioService::PlaySfx(clip, volumeDb) : kInvalidVoice;
}

void Load(const char* name) { Clip(name); }

VoiceId Loop(const char* name, float volumeDb) {
    AudioClipPtr clip = Clip(name);
    return clip ? AudioService::PlaySfx(clip, volumeDb, true) : kInvalidVoice;
}

void Stop(VoiceId voice) {
    if (voice != kInvalidVoice) AudioService::Stop(voice);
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
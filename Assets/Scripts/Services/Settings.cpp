#include "Settings.h"

#include "ClampPrompts.h"
#include "Music.h"
#include "SaveData.h"
#include "Shield.h"
#include "Sparks.h"

#include "Engine/Audio/AudioService.h"
#include "Engine/Components/Rendering/SubViewport.h"
#include "Engine/Diagnostics/Log.h"
#include "Engine/Rendering/RenderSettings.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Text.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>

using namespace strace;

namespace anomaly {

namespace {

const std::map<std::string, int>& Defaults() {
    static const std::map<std::string, int> d = {
        {"fullscreen", 0},     {"vsync", 1},           {"master_volume", 8}, {"music_volume", 7},
        {"sfx_volume", 8},     {"mute_unfocused", 1},  {"reduce_flashing", 0}, {"bloom", 1},
        {"extra_lights", 1},   {"graphics", 2},        {"show_fps", 0},
    };
    return d;
}

struct State {
    std::map<std::string, int> values = Defaults();
    bool loaded = false;
    bool sandbox = false;
};

State& Get_() {
    static State s;
    return s;
}

const char* File() { return Get_().sandbox ? "settings-test.cfg" : "settings.cfg"; }

float LevelToDb(int level) {
    if (level <= 0) return -80.0f;
    return 20.0f * std::log10(static_cast<float>(level) / Settings::kLevelMax);
}

bool IsBool(const std::string& id) {
    return id != "master_volume" && id != "music_volume" && id != "sfx_volume" && id != "graphics";
}

void Apply(const std::string& id, int v) {
    if (id == "vsync") {
        RenderSettings::SetVsync(v != 0);
    } else if (id == "master_volume") {
        AudioService::SetBusVolumeDb(AudioBus::Master, LevelToDb(v));
    } else if (id == "sfx_volume") {
        AudioService::SetBusVolumeDb(AudioBus::Sfx, LevelToDb(v));
    } else if (id == "music_volume") {
        Music::SetLevelDb(LevelToDb(v));
    } else if (id == "graphics") {
        RenderSettings::SetShadowQuality(v >= Settings::High ? ShadowQuality::High
                                                             : (v == Settings::Medium ? ShadowQuality::Medium
                                                                                      : ShadowQuality::Low));
    } else if (id == "reduce_flashing") {
        Shield::SetCalm(v != 0);
        Sparks::SetCalm(v != 0);
        ClampPrompts::SetCalm(v != 0);
    } else if (id == "extra_lights") {
        // Los rebotes de relleno de la sala: luz decorativa, la primera en irse
        // en un equipo lento. Ocultar una luz no cuesta nada.
        if (GameObject* room = FindByPath(SceneService::MutableRoots(), "RoomLights")) {
            for (const auto& c : room->children) {
                if (c && c->name.rfind("Bounce", 0) == 0) c->active = v != 0;
            }
        }
    } else if (id == "bloom") {
        if (GameObject* pv = FindByPath(SceneService::MutableRoots(), "PixelViewport")) {
            for (const auto& comp : pv->components) {
                if (auto* sv = dynamic_cast<SubViewport*>(comp.get())) sv->bloom = v != 0;
            }
        }
    }
    // fullscreen y mute_unfocused: ver Settings.h. show_fps lo lee DebugHud.
}

void Load() {
    State& s = Get_();
    s.loaded = true;
    s.values = Defaults();
    std::string text;
    if (!SaveData::Read(File(), text)) return;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string value = line.substr(eq + 1);
        auto it = s.values.find(key);
        if (it == s.values.end()) continue;
        if (value == "true") it->second = 1;
        else if (value == "false") it->second = 0;
        else it->second = std::atoi(value.c_str());
    }
}

void Save() {
    std::string out = "[settings]\n";
    for (const auto& [k, v] : Get_().values) {
        out += k + "=" + (IsBool(k) ? (v ? "true" : "false") : std::to_string(v)) + "\n";
    }
    SaveData::Write(File(), out);
}

} // namespace

void Settings::Install() {
    State& s = Get_();
    if (!s.loaded) Load();
    for (const auto& [k, v] : s.values) Apply(k, v);
}

int Settings::Get(const std::string& id) {
    State& s = Get_();
    if (!s.loaded) Load();
    auto it = s.values.find(id);
    return it == s.values.end() ? 0 : it->second;
}

bool Settings::Known(const std::string& id) { return Defaults().count(id) != 0; }

void Settings::Set(const std::string& id, int value) {
    State& s = Get_();
    if (!s.loaded) Load();
    auto it = s.values.find(id);
    if (it == s.values.end()) {
        Log::Warn(L"[settings] ajuste desconocido: " + Utf8ToWide(id));
        return;
    }
    if (id == "graphics") value = std::clamp(value, 0, 2);
    else if (!IsBool(id)) value = std::clamp(value, 0, kLevelMax);
    else value = value ? 1 : 0;
    if (it->second == value) return;
    it->second = value;
    Apply(id, value);
    Save();
}

void Settings::SetSandbox(bool sandbox) {
    State& s = Get_();
    if (s.sandbox == sandbox) return;
    s.sandbox = sandbox;
    Load();
}

} // namespace anomaly

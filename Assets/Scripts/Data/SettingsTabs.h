#pragma once

// Las tres pestanas de ajustes (CrtTerminal.SETTING_TABS del original). Una
// sola tabla para el monitor y la pausa: con dos, un ajuste nuevo apareceria
// en uno y faltaria en el otro.

namespace anomaly::settings_ui {

struct Row {
    const char* id;
    const char* label;
    char kind; // t = ON/OFF, l = barra 0..10, g = HIGH/MED/FAST
    const char* desc;
};
struct Tab {
    const char* name;
    Row rows[4];
    int count;
};
inline const Tab kTabs[] = {
    {"DISPLAY",
     {{"fullscreen", "FULLSCREEN", 't', "WINDOWED OR FULL SCREEN"},
      {"vsync", "VSYNC", 't', "LOCK FPS TO SCREEN RATE"},
      {"show_fps", "SHOW FPS", 't', "FRAMES PER SECOND COUNTER"},
      {"reduce_flashing", "REDUCE FLASHING", 't', "SOFTER ALARMS AND FLASHES"}},
     4},
    {"GRAPHICS",
     {{"graphics", "QUALITY", 'g', "MED: NO SHADOWS  FAST: +FPS"},
      {"bloom", "BLOOM", 't', "GLOW AROUND BRIGHT LIGHTS"},
      {"extra_lights", "EXTRA LIGHTS", 't', "DECORATIVE OUTSIDE LIGHTS"}},
     3},
    {"AUDIO",
     {{"master_volume", "MASTER VOLUME", 'l', "OVERALL VOLUME"},
      {"music_volume", "MUSIC VOLUME", 'l', "SOUNDTRACK VOLUME"},
      {"sfx_volume", "SFX VOLUME", 'l', "EFFECTS VOLUME"},
      {"mute_unfocused", "MUTE IN BACKGROUND", 't', "SILENCE WHEN APP IS HIDDEN"}},
     4},
};
constexpr int kTabCount = 3;

} // namespace anomaly::settings_ui

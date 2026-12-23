#pragma once

#include "Engine/Audio/AudioMixer.h"

namespace anomaly::sfxfile {

void Play(const char* name, float volumeDb = 0.0f);
strace::VoiceId Start(const char* name, float volumeDb = 0.0f);
void Load(const char* name);
strace::VoiceId Loop(const char* name, float volumeDb = 0.0f, float fadeIn = 0.6f);
void Stop(strace::VoiceId voice, float fadeOut = 0.35f);
void Volume(strace::VoiceId voice, float volumeDb);
int Loaded();
int Missing();

}
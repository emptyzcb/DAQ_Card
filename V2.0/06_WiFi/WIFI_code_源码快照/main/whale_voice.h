#pragma once
#include <cstddef>
#include <cstdint>
#include "voice_ports.h"
void whale_voice_bind(VoiceIO io);
bool whale_voice_ready();
// Sequential ASR -> chat -> TTS, using this board's I2S output.
bool whale_voice_turn(const PcmSource& clip,size_t samples);
// Finish an interrupted chat with its original persisted ID before new audio.
bool whale_voice_resume();
void whale_voice_close();
// Preserve a pending operation's ID, but suppress its old reply after standby.
void whale_voice_cancel_turn();

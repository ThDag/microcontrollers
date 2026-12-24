#pragma once

#include "MicAudio.h"

namespace MicNetwork {
constexpr char Name[] = "MicStream";
// Read and clear a previous MicStream fault once at boot.
const char *takeReset(const char *&stage);
bool begin();
bool service();
void stop();
const char *password();
bool listening();
void setMuted(bool muted);
void publish(const MicAudio::Frame &frame);
void notifyMuted();
}

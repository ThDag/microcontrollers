#pragma once

#include "MicAudio.h"

namespace MicNetwork {
constexpr char Name[] = "MicStream";
bool begin();
void stop();
const char *password();
bool listening();
void setMuted(bool muted);
void publish(const MicAudio::Frame &frame);
void notifyMuted();
}

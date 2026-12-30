#pragma once

#include "MouseMotion.h"

namespace BluetoothMouse {
constexpr char Name[] = "Air Mouse";
void open();
bool linked(); // a computer is connected, perhaps not yet ready
bool ready();  // reports can be sent
void send(uint8_t buttons, MouseDelta delta = {});
void close();
}

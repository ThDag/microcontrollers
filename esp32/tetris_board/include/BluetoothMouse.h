#pragma once

#include "MouseMotion.h"

namespace BluetoothMouse {
constexpr char Name[] = "Air Mouse";
void open();
bool ready();
void send(uint8_t buttons, MouseDelta delta = {});
void close();
}

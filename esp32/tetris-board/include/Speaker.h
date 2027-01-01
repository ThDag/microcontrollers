#pragma once

// Plays a stream of samples on the buzzer, in place of Sound's single tones.
// It uses the same I2S unit as the microphone, so only one can run at a time.
namespace Speaker {
bool begin(int rate);
// Takes as many samples as fit now, without waiting, and returns how many.
int write(const short *samples, int count);
void end(); // hands the buzzer back to Sound
}

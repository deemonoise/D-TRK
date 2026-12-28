#pragma once

namespace brick {
// Only the launcher that leased KNULLI's built-in audiocodec supplies DTRK_BRICK_ADC.
// The recorder opens the capture path while a MIC/LINE meter or take is active.
bool acquireCaptureControls(bool microphone);
void releaseCaptureControls();
// For the directly leased Brick microphone, the saved gain's midpoint is unity.
int microphoneGainDb(int gain);
#ifdef DTRK_BRICK_OS
// Returns ALSA device name (e.g. "hw:1,0") of an external USB Audio interface on the top Host port, or nullptr.
const char* externalLineCaptureDevice();
bool hasExternalLineInput();
#endif
}  // namespace brick

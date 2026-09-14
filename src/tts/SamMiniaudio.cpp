#include "SamMiniaudio.h"

#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

extern "C" {
#include <sam/reciter.h>
#include <sam/sam.h>
// SAM expects its caller to define this (upstream does it in main.c).
int debug = 0;
}

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>

SamMiniaudio::SamMiniaudio() : device(new ma_device()) {}

SamMiniaudio::~SamMiniaudio() {
  if (deviceReady) ma_device_uninit(device);
  delete device;
}

bool SamMiniaudio::Init() {
  ma_device_config config = ma_device_config_init(ma_device_type_playback);
  config.playback.format = ma_format_u8;
  config.playback.channels = 1;
  config.sampleRate = SAMPLE_RATE;
  config.dataCallback = DataCallback;
  config.pUserData = this;

  if (ma_device_init(nullptr, &config, device) != MA_SUCCESS) {
    std::cerr << "SamMiniaudio: no playback device" << std::endl;
    return false;
  }
  if (ma_device_start(device) != MA_SUCCESS) {
    std::cerr << "SamMiniaudio: cannot start playback device" << std::endl;
    ma_device_uninit(device);
    return false;
  }
  deviceReady = true;
  std::cout << "SamMiniaudio: " << GetBackendName() << " backend, device \""
            << device->playback.name << "\"" << std::endl;
  return true;
}

const char* SamMiniaudio::GetBackendName() const {
  return deviceReady ? ma_get_backend_name(device->pContext->backend) : "none";
}

bool SamMiniaudio::Say(std::string text) {
  // The reciter reads 256 bytes whatever the string length, rewrites them in
  // place with the phonemes, and wants the sentence closed by '['. It only
  // understands ASCII: anything else becomes a space.
  unsigned char input[256];
  std::memset(input, 0, sizeof input);
  const size_t n = std::min(text.size(), sizeof input - 2);
  for (size_t i = 0; i < n; i++) {
    const unsigned char c = (unsigned char)text[i];
    input[i] = c < 128 ? c : ' ';
  }
  input[n] = '[';

  if (!TextToPhonemes(input)) {
    std::cerr << "SamMiniaudio: cannot convert to phonemes: " << text << std::endl;
    return false;
  }
  SetInput(input);
  if (!SAMMain()) {
    std::cerr << "SamMiniaudio: synthesis failed: " << text << std::endl;
    return false;
  }

  // bufferpos counts in 1/50 of a sample.
  char* samples = GetBuffer();
  const size_t count = (size_t)GetBufferLength() / 50;
  {
    std::lock_guard<std::mutex> lock(mutex);
    pcm.insert(pcm.end(), samples, samples + count);
    pcm.insert(pcm.end(), GAP_SAMPLES, SILENCE);
    speaking = true;
  }
  // SAMMain() mallocs a fresh 220 KB buffer on every call and never frees it
  // (its own TODO). Nothing reads it after GetBuffer(), so release it here.
  std::free(samples);
  return true;
}

bool SamMiniaudio::IsSpeaking() { return speaking; }

float SamMiniaudio::GetLevel() {
  std::lock_guard<std::mutex> lock(mutex);
  if (playPos >= pcm.size()) return 0.0f;
  const size_t end = std::min(pcm.size(), playPos + LEVEL_WINDOW);
  int peak = 0;
  for (size_t i = playPos; i < end; i++) {
    const int a = std::abs((int)pcm[i] - (int)SILENCE);
    if (a > peak) peak = a;
  }
  // SAM's output is 4-bit (steps of 16 around 128): a loud vowel peaks near
  // 112, so normalise on that rather than on the full 128.
  return std::min(1.0f, (float)peak / 112.0f);
}

void SamMiniaudio::DataCallback(ma_device* device, void* output, const void*,
                                uint32_t frameCount) {
  static_cast<SamMiniaudio*>(device->pUserData)->Fill((uint8_t*)output, frameCount);
}

void SamMiniaudio::Fill(uint8_t* out, size_t frames) {
  std::unique_lock<std::mutex> lock(mutex, std::try_to_lock);
  if (!lock.owns_lock()) {
    std::memset(out, SILENCE, frames);
    return;
  }
  const size_t available = pcm.size() - playPos;
  const size_t n = std::min(frames, available);
  std::memcpy(out, pcm.data() + playPos, n);
  std::memset(out + n, SILENCE, frames - n);
  playPos += n;
  if (playPos >= pcm.size()) {
    pcm.clear();
    playPos = 0;
    speaking = false;
  }
}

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
#include <chrono>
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
  Utterance utterance;
  utterance.text = std::move(text);
  utterance.samples.reserve(count + GAP_SAMPLES);
  utterance.samples.insert(utterance.samples.end(), samples, samples + count);
  utterance.samples.insert(utterance.samples.end(), GAP_SAMPLES, SILENCE);
  // SAMMain() mallocs a fresh 220 KB buffer on every call and never frees it
  // (its own TODO). Nothing reads it after GetBuffer(), so release it here.
  std::free(samples);
  {
    std::lock_guard<std::mutex> lock(mutex);
    queue.push_back(std::move(utterance));
    speaking = true;
  }
  return true;
}

bool SamMiniaudio::IsSpeaking() { return speaking; }

float SamMiniaudio::GetLevel() {
  std::lock_guard<std::mutex> lock(mutex);
  if (queue.empty()) return 0.0f;
  const std::vector<uint8_t>& pcm = queue.front().samples;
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

std::string SamMiniaudio::GetCurrentText() {
  std::lock_guard<std::mutex> lock(mutex);
  // Only once its first samples went out: before that the subtitle would
  // start typing a sentence the voice has not begun.
  if (queue.empty() || !frontStarted) return "";
  return queue.front().text;
}

uint32_t SamMiniaudio::GetUtteranceId() { return utteranceId; }

static int64_t NowMs() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

void SamMiniaudio::Hold(bool h) { holdUntilMs = h ? NowMs() + HOLD_LEASE_MS : 0; }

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
  size_t done = 0;
  while (done < frames && !queue.empty()) {
    const std::vector<uint8_t>& pcm = queue.front().samples;
    if (!frontStarted) {
      frontStarted = true;
      utteranceId++;
    }
    const size_t n = std::min(frames - done, pcm.size() - playPos);
    std::memcpy(out + done, pcm.data() + playPos, n);
    done += n;
    playPos += n;
    if (playPos < pcm.size()) break;
    // This sentence is over. Held: keep it current and play silence until
    // whoever holds lets go (or stops renewing). Otherwise move on now.
    if (NowMs() < holdUntilMs) break;
    queue.pop_front();
    playPos = 0;
    frontStarted = false;
  }
  std::memset(out + done, SILENCE, frames - done);
  speaking = !queue.empty();
}

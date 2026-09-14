#pragma once

#include <IDrzSam.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

struct ma_device;

/**
 * SAM text-to-speech played through miniaudio.
 *
 * Say() synthesises the sentence synchronously (a few ms, SAM was written for
 * a C64) and appends the samples to a queue that the miniaudio device drains
 * from its own audio thread, so several Say() calls play back to back and the
 * caller never waits for the audio. Without a usable sound backend miniaudio
 * falls back to its null device, which still consumes the queue in real time:
 * IsSpeaking() / GetLevel() keep working (and so does the lip-sync) even
 * when nothing can be heard.
 *
 * SAM keeps all its state in globals, so Say() must always be called from the
 * same thread (the engine loop). Output format is fixed: u8 mono 22 050 Hz.
 */
class SamMiniaudio : public drz::IDrzSam {
public:
  SamMiniaudio();
  ~SamMiniaudio() override;

  /// Opens the playback device. False if even the null backend failed; Say()
  /// then still synthesises but nothing is played.
  bool Init();

  bool Say(std::string text) override;
  bool IsSpeaking() override;
  float GetLevel() override;

  /// Name of the miniaudio backend in use ("ALSA", "PulseAudio", "Null"...).
  const char* GetBackendName() const;

private:
  static constexpr int SAMPLE_RATE = 22050;
  static constexpr uint8_t SILENCE = 0x80;  // u8 samples are centred on 128
  /// Silence appended after each sentence so two Say() do not run together.
  static constexpr size_t GAP_SAMPLES = SAMPLE_RATE * 150 / 1000;
  /// GetLevel() looks this far ahead of the playback position; it roughly
  /// covers the device latency, so the mouth moves with the voice, not after.
  static constexpr size_t LEVEL_WINDOW = SAMPLE_RATE * 40 / 1000;

  static void DataCallback(ma_device* device, void* output, const void* input,
                           uint32_t frameCount);
  void Fill(uint8_t* out, size_t frames);

  ma_device* device = nullptr;
  bool deviceReady = false;

  // pcm holds the sentences still to play, back to back; playPos is where the
  // audio thread is. Both are protected by mutex; the audio callback only
  // try_locks and outputs silence when it loses the race.
  std::mutex mutex;
  std::vector<uint8_t> pcm;
  size_t playPos = 0;
  std::atomic<bool> speaking{false};
};

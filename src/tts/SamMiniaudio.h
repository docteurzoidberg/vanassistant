#pragma once

#include <IDrzSam.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

struct ma_device;

/**
 * SAM text-to-speech played through miniaudio.
 *
 * Say() synthesises the sentence synchronously (a few ms, SAM was written for
 * a C64) and appends it to a queue of sentences that the miniaudio device
 * plays one after the other from its own audio thread: sentences never
 * overlap and the caller never waits for the audio. The queue is the single
 * source of truth for what is being said — GetCurrentText() / GetUtteranceId()
 * expose the sentence being played so a subtitle needs no queue of its own,
 * and Hold(true) keeps that sentence current (silence after its audio) until
 * the subtitle lets go.
 *
 * Without a usable sound backend miniaudio falls back to its null device,
 * which still consumes the queue in real time: IsSpeaking(), GetLevel() and
 * the subtitle keep working when nothing can be heard.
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
  std::string GetCurrentText() override;
  uint32_t GetUtteranceId() override;
  void Hold(bool hold) override;

  /// Name of the miniaudio backend in use ("ALSA", "PulseAudio", "Null"...).
  const char* GetBackendName() const;

private:
  static constexpr int SAMPLE_RATE = 22050;
  static constexpr uint8_t SILENCE = 0x80;  // u8 samples are centred on 128
  /// Silence appended to each sentence so two of them never run together.
  static constexpr size_t GAP_SAMPLES = SAMPLE_RATE * 150 / 1000;
  /// GetLevel() looks this far ahead of the playback position; it roughly
  /// covers the device latency, so the mouth moves with the voice, not after.
  static constexpr size_t LEVEL_WINDOW = SAMPLE_RATE * 40 / 1000;

  struct Utterance {
    std::string text;
    std::vector<uint8_t> samples;  // the voice, then GAP_SAMPLES of silence
  };

  static void DataCallback(ma_device* device, void* output, const void* input,
                           uint32_t frameCount);
  void Fill(uint8_t* out, size_t frames);

  ma_device* device = nullptr;
  bool deviceReady = false;

  // queue.front() is the sentence being played (or held), playPos the audio
  // thread's position in it. Both are protected by mutex; the audio callback
  // only try_locks and outputs silence when it loses the race.
  std::mutex mutex;
  std::deque<Utterance> queue;
  size_t playPos = 0;
  bool frontStarted = false;
  std::atomic<uint32_t> utteranceId{0};
  /// Hold(true) renews a lease this long; past it the queue moves on, so a
  /// subtitle whose page stopped updating cannot block the voice for good.
  static constexpr int64_t HOLD_LEASE_MS = 500;
  std::atomic<int64_t> holdUntilMs{0};
  std::atomic<bool> speaking{false};
};

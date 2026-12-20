#include "pocket/player.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include <miniaudio.h>

#include "pocket/onset_detector.hpp"
#include "pocket/playback_stream.hpp"
#include "timing_ring.hpp"

namespace pocket {

namespace {

// A loop is two 32-bit frame indices packed into one atomic word, so the
// callback can never see a new start paired with an old end.
constexpr std::uint64_t kNoLoop = ~std::uint64_t{0};

std::uint64_t pack_loop(std::size_t start, std::size_t end) {
  return (static_cast<std::uint64_t>(start) << 32) | static_cast<std::uint32_t>(end);
}

static_assert(std::atomic<float>::is_always_lock_free);
static_assert(std::atomic<bool>::is_always_lock_free);
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
static_assert(std::atomic<std::size_t>::is_always_lock_free);

}  // namespace

struct Player::Impl {
  explicit Impl(const AudioBuffer& source) : stream(source), detector(source.sample_rate()) {}

  PlaybackStream stream;  // touched only by the audio callback once playing
  OnsetDetector detector;  // likewise

  // Written by the UI thread, read by the callback. Relaxed is enough: each
  // is a self-contained value and none guards other memory.
  std::atomic<float> speed{1.0f};
  std::atomic<bool> metronome{false};
  std::atomic<std::uint64_t> loop{kNoLoop};
  std::atomic<bool> restart_pending{false};
  std::atomic<std::size_t> count_in_beats{0};  // 0 = no count-in requested
  std::atomic<float> sensitivity{0.5f};

  // Written by the callback, read by the UI thread.
  std::atomic<std::size_t> position{0};
  std::atomic<bool> finished{false};
  std::atomic<float> input_level{0.0f};
  detail::TimingRing timing;  // beats and hits, callback to UI thread

  // Callback-only.
  std::uint64_t applied_loop = kNoLoop;
  float applied_sensitivity = 0.5f;
  // Output frames since the device started: the clock for beats and hits.
  // In duplex mode input frame i of a block arrives alongside output frame
  // i, so one counter times both; the fixed delay between them is latency,
  // which the scorer takes off.
  std::uint64_t clock = 0;
  std::array<std::size_t, 64> hits{};

  bool listening = false;
  ma_device device{};

  // Member of Impl, not a free function, so it can reach Impl (a private
  // nested type of Player) without needing outside access to it.
  //
  // Real-time audio callback: no allocation, no locks, no syscalls -- the
  // stream renders into the device buffer directly, and every control comes
  // in through the atomics above.
  static void data_callback(ma_device* device, void* output, const void* input,
                             ma_uint32 frame_count) {
    auto* impl = static_cast<Impl*>(device->pUserData);
    auto& stream = impl->stream;

    // Loop before seek, so a restart while looping lands on the new loop's
    // start.
    const std::uint64_t loop = impl->loop.load(std::memory_order_relaxed);
    if (loop != impl->applied_loop) {
      if (loop == kNoLoop) {
        stream.clear_loop();
      } else {
        stream.set_loop(static_cast<std::size_t>(loop >> 32),
                        static_cast<std::size_t>(loop & 0xFFFFFFFFu));
      }
      impl->applied_loop = loop;
    }
    if (impl->restart_pending.exchange(false, std::memory_order_relaxed)) {
      stream.seek(0);
    }
    const float speed = impl->speed.load(std::memory_order_relaxed);
    if (const std::size_t beats = impl->count_in_beats.exchange(0, std::memory_order_relaxed)) {
      stream.start_count_in(beats, speed);
    }

    const auto channels = static_cast<std::size_t>(device->playback.channels);
    const auto requested_frames = static_cast<std::size_t>(frame_count);
    const std::span<float> out(static_cast<float*>(output), requested_frames * channels);

    const std::size_t written =
        stream.render(out, speed, impl->metronome.load(std::memory_order_relaxed));
    // Song over mid-callback: pad with silence rather than leaving whatever
    // garbage was already in the device's output buffer.
    std::fill(out.begin() + static_cast<std::ptrdiff_t>(written * channels), out.end(), 0.0f);

    impl->position.store(stream.position(), std::memory_order_relaxed);
    impl->finished.store(written < requested_frames, std::memory_order_relaxed);

    for (const std::size_t frame : stream.rendered_beats()) {
      impl->timing.push({TimingEvent::Kind::beat, impl->clock + frame});
    }
    if (input != nullptr) {
      impl->detect_hits(std::span(static_cast<const float*>(input), requested_frames));
    }
    impl->clock += requested_frames;
  }

  // Audio thread. `input` is mono, one sample per output frame.
  void detect_hits(std::span<const float> input) {
    const float wanted = sensitivity.load(std::memory_order_relaxed);
    if (wanted != applied_sensitivity) {
      detector.set_sensitivity(wanted);
      applied_sensitivity = wanted;
    }

    const std::size_t count = detector.process(input, hits);
    for (std::size_t i = 0; i < count; ++i) {
      timing.push({TimingEvent::Kind::hit, clock + hits[i]});
    }

    // Peak with a gentle fall, so the UI's slower frame rate still sees
    // short hits on the meter.
    float peak = input_level.load(std::memory_order_relaxed) * 0.9f;
    for (const float sample : input) {
      peak = std::max(peak, std::abs(sample));
    }
    input_level.store(std::min(peak, 1.0f), std::memory_order_relaxed);
  }
};

std::optional<Player> Player::create(const AudioBuffer& source,
                                     std::span<const double> beat_seconds, bool listen) {
  // On the heap so the callback's pUserData stays valid when Player moves.
  auto* impl = new Impl(source);
  impl->stream.set_beats(beat_seconds);

  const auto open = [&](ma_device_type type) {
    ma_device_config config = ma_device_config_init(type);
    config.playback.format = ma_format_f32;
    config.playback.channels = source.channel_count();
    config.capture.format = ma_format_f32;
    config.capture.channels = 1;
    config.sampleRate = source.sample_rate();
    config.dataCallback = Impl::data_callback;
    config.pUserData = impl;
    return ma_device_init(nullptr, &config, &impl->device) == MA_SUCCESS;
  };

  impl->listening = listen && open(ma_device_type_duplex);
  if (!impl->listening && !open(ma_device_type_playback)) {
    delete impl;
    return std::nullopt;
  }

  return Player(impl);
}

Player::~Player() {
  if (impl_ != nullptr) {
    ma_device_uninit(&impl_->device);
    delete impl_;
  }
}

Player::Player(Player&& other) noexcept : impl_(other.impl_) { other.impl_ = nullptr; }

Player& Player::operator=(Player&& other) noexcept {
  if (this != &other) {
    if (impl_ != nullptr) {
      ma_device_uninit(&impl_->device);
      delete impl_;
    }
    impl_ = other.impl_;
    other.impl_ = nullptr;
  }
  return *this;
}

void Player::start() { ma_device_start(&impl_->device); }

void Player::pause() { ma_device_stop(&impl_->device); }

// Same primitive as start(): ma_device_start on an already-stopped device
// resumes exactly where it left off, because nothing about stopping the
// device touches the stream (see Impl::data_callback above).
void Player::resume() { ma_device_start(&impl_->device); }

// The seek itself happens on the audio thread, the only one that touches
// the stream, so position_frames() catches up once the device runs again.
// finished is cleared here so a poll right after restart() doesn't still
// see the old end of song.
void Player::restart() {
  impl_->restart_pending.store(true, std::memory_order_relaxed);
  impl_->finished.store(false, std::memory_order_relaxed);
}

void Player::count_in(std::size_t beats) {
  impl_->count_in_beats.store(beats, std::memory_order_relaxed);
}

void Player::set_speed(float speed) { impl_->speed.store(speed, std::memory_order_relaxed); }

void Player::set_metronome(bool on) { impl_->metronome.store(on, std::memory_order_relaxed); }

void Player::set_loop(std::size_t start_frame, std::size_t end_frame) {
  if (start_frame >= end_frame) {
    clear_loop();
    return;
  }
  impl_->loop.store(pack_loop(start_frame, end_frame), std::memory_order_relaxed);
}

void Player::clear_loop() { impl_->loop.store(kNoLoop, std::memory_order_relaxed); }

bool Player::finished() const noexcept {
  return impl_->finished.load(std::memory_order_relaxed);
}

std::size_t Player::position_frames() const noexcept {
  return impl_->position.load(std::memory_order_relaxed);
}

bool Player::listening() const noexcept { return impl_->listening; }

void Player::set_sensitivity(float sensitivity) {
  impl_->sensitivity.store(sensitivity, std::memory_order_relaxed);
}

void Player::drain_timing(std::vector<TimingEvent>& out) {
  TimingEvent event;
  while (impl_->timing.pop(event)) {
    out.push_back(event);
  }
}

float Player::input_level() const noexcept {
  return impl_->input_level.load(std::memory_order_relaxed);
}

}  // namespace pocket

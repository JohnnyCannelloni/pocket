#include "pocket/player.hpp"

#include <atomic>
#include <cstddef>
#include <cstring>

#include <miniaudio.h>

namespace pocket {

struct Player::Impl {
  const AudioBuffer* buffer;
  std::atomic<std::size_t> cursor{0};
  ma_device device{};

  // Member of Impl, not a free function, so it can reach Impl (a private
  // nested type of Player) without needing outside access to it.
  //
  // Real-time audio callback: no allocation, no locks beyond the atomic
  // cursor, no syscalls. Nothing else writes the cursor.
  static void data_callback(ma_device* device, void* output, const void* /*input*/,
                             ma_uint32 frame_count) {
    auto* impl = static_cast<Impl*>(device->pUserData);
    const auto samples = impl->buffer->samples();
    const auto channels = static_cast<std::size_t>(impl->buffer->channel_count());
    const auto total_frames = impl->buffer->frame_count();

    const std::size_t start_frame = impl->cursor.load(std::memory_order_relaxed);
    const std::size_t frames_available =
        start_frame < total_frames ? total_frames - start_frame : std::size_t{0};
    const auto requested_frames = static_cast<std::size_t>(frame_count);
    const std::size_t frames_to_copy =
        frames_available < requested_frames ? frames_available : requested_frames;

    auto* out = static_cast<float*>(output);
    if (frames_to_copy > 0) {
      std::memcpy(out, samples.data() + start_frame * channels,
                  frames_to_copy * channels * sizeof(float));
    }
    if (frames_to_copy < requested_frames) {
      // Buffer exhausted mid-callback: pad the rest with silence rather than
      // leaving whatever garbage was already in the device's output buffer.
      std::memset(out + frames_to_copy * channels, 0,
                  (requested_frames - frames_to_copy) * channels * sizeof(float));
    }

    impl->cursor.store(start_frame + frames_to_copy, std::memory_order_relaxed);
  }
};

std::optional<Player> Player::create(const AudioBuffer& buffer) {
  auto* impl = new Impl{&buffer, {}, {}};

  ma_device_config config = ma_device_config_init(ma_device_type_playback);
  config.playback.format = ma_format_f32;
  config.playback.channels = buffer.channel_count();
  config.sampleRate = buffer.sample_rate();
  config.dataCallback = Impl::data_callback;
  config.pUserData = impl;

  if (ma_device_init(nullptr, &config, &impl->device) != MA_SUCCESS) {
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
// device touches the cursor (see Impl::data_callback above).
void Player::resume() { ma_device_start(&impl_->device); }

void Player::restart() { impl_->cursor.store(0, std::memory_order_relaxed); }

bool Player::finished() const noexcept {
  return impl_->cursor.load(std::memory_order_relaxed) >= impl_->buffer->frame_count();
}

std::size_t Player::position_frames() const noexcept {
  return impl_->cursor.load(std::memory_order_relaxed);
}

}  // namespace pocket

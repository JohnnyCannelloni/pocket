#include "pocket/playback_stream.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <span>
#include <vector>

namespace pocket {

namespace {

// 20 ms is long enough to contain a full pitch period down to about 80 Hz (a
// low male voice or bass note has a ~12.5 ms period) while staying short
// enough that a transient inside one window doesn't smear -- the window
// length textbook WSOLA implementations use for speech and music alike.
constexpr double kWindowDurationSeconds = 0.02;

// 50% overlap is the ratio at which a Hann window satisfies COLA (constant
// overlap-add): two copies offset by half their length sum to a flat gain,
// so plain overlap-add needs no extra shaping to sound even.
constexpr double kOverlapRatio = 0.5;

// Splice points are searched within +-half a synthesis hop of the nominal
// analysis position. Wide enough to find a well-aligned splice for most
// musical fundamentals without drifting far enough to noticeably change the
// requested stretch factor.
constexpr double kToleranceRatio = 0.5;

// The metronome click: a short 1 kHz tick. The decay reaches near-silence by
// the end, so cutting it off there isn't audible.
constexpr double kClickFrequencyHz = 1000.0;
constexpr double kClickSeconds = 0.03;
constexpr double kClickDecaySeconds = kClickSeconds / 5.0;
constexpr float kClickAmplitude = 0.5f;

std::vector<float> synthesize_click(std::uint32_t sample_rate) {
  std::vector<float> click(
      static_cast<std::size_t>(kClickSeconds * static_cast<double>(sample_rate)));
  for (std::size_t i = 0; i < click.size(); ++i) {
    const double t = static_cast<double>(i) / static_cast<double>(sample_rate);
    const double envelope = std::exp(-t / kClickDecaySeconds);
    const double wave = std::sin(2.0 * std::numbers::pi * kClickFrequencyHz * t);
    click[i] = static_cast<float>(kClickAmplitude * envelope * wave);
  }
  return click;
}

std::vector<float> hann_window(std::size_t n) {
  std::vector<float> window(n);
  if (n == 1) {
    window[0] = 1.0f;
    return window;
  }
  for (std::size_t i = 0; i < n; ++i) {
    const double phase = 2.0 * std::numbers::pi * static_cast<double>(i) /
                          static_cast<double>(n - 1);
    window[i] = static_cast<float>(0.5 * (1.0 - std::cos(phase)));
  }
  return window;
}

// Downmixed to mono purely to drive the alignment search below: correlating
// one averaged signal (rather than an arbitrary single channel) is robust to
// channels differing in level, and applying the same splice offset to every
// channel keeps the stereo image intact.
std::vector<float> downmix(std::span<const float> samples, std::size_t channels,
                            std::size_t frame_count) {
  std::vector<float> mono(frame_count);
  for (std::size_t i = 0; i < frame_count; ++i) {
    float sum = 0.0f;
    for (std::size_t ch = 0; ch < channels; ++ch) {
      sum += samples[i * channels + ch];
    }
    mono[i] = sum / static_cast<float>(channels);
  }
  return mono;
}

// Nearly all of the stretcher's time is spent here. Summing into independent
// lanes lets the compiler use SIMD: it can't reorder a single running float
// sum on its own, because that changes the rounding.
float dot_product(std::span<const float> a, std::span<const float> b) {
  constexpr std::size_t kLanes = 16;
  std::array<float, kLanes> lanes{};

  const std::size_t vectorized = a.size() - a.size() % kLanes;
  for (std::size_t i = 0; i < vectorized; i += kLanes) {
    for (std::size_t lane = 0; lane < kLanes; ++lane) {
      lanes[lane] += a[i + lane] * b[i + lane];
    }
  }

  float sum = 0.0f;
  for (const float lane : lanes) {
    sum += lane;
  }
  for (std::size_t i = vectorized; i < a.size(); ++i) {
    sum += a[i] * b[i];
  }
  return sum;
}

// Finds the offset in [lo, hi] whose `length`-frame run most resembles the
// reference run at `reference_start` -- plain dot-product cross-correlation,
// maximized over candidates. Unnormalized: within a tolerance window this
// small (a few ms), energy doesn't swing enough for louder-but-worse-aligned
// candidates to win, so the extra normalization pass isn't worth the cost.
std::size_t best_offset(std::span<const float> mono, std::size_t reference_start,
                         std::size_t length, std::size_t lo, std::size_t hi) {
  const auto reference = mono.subspan(reference_start, length);
  std::size_t best = lo;
  float best_score = -std::numeric_limits<float>::infinity();
  for (std::size_t offset = lo; offset <= hi; ++offset) {
    const float score = dot_product(reference, mono.subspan(offset, length));
    if (score > best_score) {
      best_score = score;
      best = offset;
    }
  }
  return best;
}

}  // namespace

PlaybackStream::PlaybackStream(const AudioBuffer& source)
    : source_(&source),
      channels_(source.channel_count()),
      frame_count_(source.frame_count()) {
  // A window must fit inside the source at least once. For a source shorter
  // than the nominal window, this just shrinks the window to fit -- there's
  // too little audio for splicing to matter.
  const auto nominal_window = static_cast<std::size_t>(
      kWindowDurationSeconds * static_cast<double>(source.sample_rate()));
  window_ = std::clamp<std::size_t>(nominal_window, 1, std::max<std::size_t>(frame_count_, 1));
  hop_ = std::max<std::size_t>(
      1, static_cast<std::size_t>(static_cast<double>(window_) * kOverlapRatio));
  tolerance_ = static_cast<std::size_t>(static_cast<double>(hop_) * kToleranceRatio);
  max_offset_ = frame_count_ >= window_ ? frame_count_ - window_ : 0;

  hann_ = hann_window(window_);
  mono_ = downmix(source.samples(), channels_, frame_count_);
  accum_.assign(window_ * channels_, 0.0f);
  weight_.assign(window_, 0.0f);
  ready_.assign(hop_ * channels_, 0.0f);

  click_ = synthesize_click(source.sample_rate());
  click_pos_ = click_.size();
  count_click_pos_ = click_.size();
}

void PlaybackStream::set_beats(std::span<const double> beat_seconds) {
  const auto sample_rate = static_cast<double>(source_->sample_rate());
  beat_frames_.clear();
  for (const double seconds : beat_seconds) {
    const double frame = seconds * sample_rate;
    // Written as a negated in-range test so NaN is skipped too.
    if (!(frame >= 0.0 && frame < static_cast<double>(frame_count_))) {
      continue;
    }
    beat_frames_.push_back(frame);
  }
  std::sort(beat_frames_.begin(), beat_frames_.end());
}

void PlaybackStream::seek(std::size_t source_frame) {
  source_frame = std::min(source_frame, frame_count_);
  if (looping_ && (source_frame < loop_start_ || source_frame >= loop_end_)) {
    source_frame = loop_start_;
  }

  // Drops whatever was mid-overlap: the next window starts fresh at the new
  // position, with no previous window to splice against.
  std::fill(accum_.begin(), accum_.end(), 0.0f);
  std::fill(weight_.begin(), weight_.end(), 0.0f);
  ready_len_ = 0;
  ready_pos_ = 0;
  next_pos_ = static_cast<double>(source_frame);
  first_window_ = true;
  click_pos_ = click_.size();

  pre_roll_left_ = 0;
  count_clicks_left_ = 0;
  count_click_pos_ = click_.size();
}

void PlaybackStream::set_loop(std::size_t start_frame, std::size_t end_frame) {
  end_frame = std::min(end_frame, frame_count_);
  if (start_frame >= end_frame) {
    clear_loop();
    return;
  }

  loop_start_ = start_frame;
  loop_end_ = end_frame;
  looping_ = true;

  const std::size_t pos = position();
  if (pos < start_frame || pos >= end_frame) {
    seek(start_frame);
  }
}

void PlaybackStream::clear_loop() { looping_ = false; }

void PlaybackStream::start_count_in(std::size_t beats, double speed) {
  assert(speed > 0.0);
  if (beats == 0 || beat_frames_.size() < 2) {
    return;
  }

  // The next beat at or after the position, as a distance in source frames
  // (wrapping into the loop if no beat is left before its end), and the
  // beat spacing around it.
  const auto pos = static_cast<double>(position());
  const auto next_beat = [&](double from) {
    return std::lower_bound(beat_frames_.begin(), beat_frames_.end(), from);
  };
  auto it = next_beat(pos);
  double distance = 0.0;
  if (looping_ && (it == beat_frames_.end() || *it >= static_cast<double>(loop_end_))) {
    it = next_beat(static_cast<double>(loop_start_));
    if (it != beat_frames_.end() && *it < static_cast<double>(loop_end_)) {
      distance = (static_cast<double>(loop_end_) - pos) + (*it - static_cast<double>(loop_start_));
    }
  } else if (it != beat_frames_.end()) {
    distance = *it - pos;
  }
  if (it == beat_frames_.end()) {
    --it;  // past the last beat: count in straight into the current position
  }
  const auto index = static_cast<std::size_t>(it - beat_frames_.begin());
  const double interval = index + 1 < beat_frames_.size()
                              ? beat_frames_[index + 1] - beat_frames_[index]
                              : beat_frames_[index] - beat_frames_[index - 1];

  // Everything below is in output frames. The beat lands `beats` intervals
  // after the first click; the song starts early enough to reach it then.
  // A long intro (distance > beats * interval) means no silence at all and
  // the clicks play over the intro instead.
  const double lead_in = (static_cast<double>(beats) * interval - distance) / speed;
  const double song_start = std::max(lead_in, 0.0);
  const double beat_at = song_start + distance / speed;

  pre_roll_left_ = static_cast<std::size_t>(std::round(song_start));
  count_clicks_left_ = beats;
  count_interval_ = interval / speed;
  next_count_click_ = beat_at - static_cast<double>(beats) * count_interval_;
  count_elapsed_ = 0.0;
  count_click_pos_ = click_.size();
}

std::size_t PlaybackStream::render(std::span<float> out, double speed, bool metronome) {
  assert(speed > 0.0);

  const std::size_t frames = out.size() / channels_;
  std::size_t written = 0;
  rendered_beat_count_ = 0;

  // While counting in, the song's own beats (from a long intro playing under
  // the clicks) would double the clicks, so only those after the last click
  // count.
  double last_count_click = -1.0;
  if (count_clicks_left_ > 0) {
    last_count_click = next_count_click_ +
                       static_cast<double>(count_clicks_left_ - 1) * count_interval_ -
                       count_elapsed_;
  }

  const std::size_t silence = std::min(frames, pre_roll_left_);
  std::fill_n(out.begin(), silence * channels_, 0.0f);
  pre_roll_left_ -= silence;
  written = silence;

  while (written < frames) {
    if (ready_pos_ == ready_len_ && !produce_hop(speed, metronome)) {
      break;
    }
    const std::size_t n = std::min(frames - written, ready_len_ - ready_pos_);
    if (ready_beat_ >= ready_pos_ && ready_beat_ < ready_pos_ + n) {
      const std::size_t frame = written + (ready_beat_ - ready_pos_);
      if (static_cast<double>(frame) > last_count_click) {
        note_beat(frame);
      }
    }
    std::copy_n(ready_.begin() + static_cast<std::ptrdiff_t>(ready_pos_ * channels_),
                n * channels_, out.begin() + static_cast<std::ptrdiff_t>(written * channels_));
    ready_pos_ += n;
    written += n;
  }

  mix_count_in(out.first(written * channels_));
  std::sort(rendered_beats_.begin(),
            rendered_beats_.begin() + static_cast<std::ptrdiff_t>(rendered_beat_count_));
  return written;
}

std::span<const std::size_t> PlaybackStream::rendered_beats() const {
  return std::span(rendered_beats_).first(rendered_beat_count_);
}

void PlaybackStream::note_beat(std::size_t frame) {
  if (rendered_beat_count_ < rendered_beats_.size()) {
    rendered_beats_[rendered_beat_count_++] = frame;
  }
}

void PlaybackStream::mix_count_in(std::span<float> out) {
  const std::size_t frames = out.size() / channels_;
  for (std::size_t i = 0; i < frames; ++i) {
    if (count_clicks_left_ == 0 && count_click_pos_ >= click_.size()) {
      return;
    }
    if (count_clicks_left_ > 0 && count_elapsed_ >= next_count_click_) {
      count_click_pos_ = 0;
      note_beat(i);
      --count_clicks_left_;
      next_count_click_ += count_interval_;
    }
    count_elapsed_ += 1.0;
    if (count_click_pos_ >= click_.size()) {
      continue;
    }
    const float click = click_[count_click_pos_++];
    for (std::size_t ch = 0; ch < channels_; ++ch) {
      float& sample = out[i * channels_ + ch];
      sample = std::clamp(sample + click, -1.0f, 1.0f);
    }
  }
}

std::size_t PlaybackStream::position() const {
  // Interpolates along the nominal analysis path rather than reporting the
  // spliced window's true offset, so the playhead moves smoothly at `speed`
  // instead of jittering by up to the search tolerance (~5 ms).
  double pos = next_pos_;
  if (ready_pos_ < ready_len_) {
    pos = ready_source_ + static_cast<double>(ready_pos_) * ready_speed_;
  }
  if (looping_ && pos >= static_cast<double>(loop_end_)) {
    const auto start = static_cast<double>(loop_start_);
    pos = start + std::fmod(pos - start, static_cast<double>(loop_end_ - loop_start_));
  }
  return std::min(static_cast<std::size_t>(pos), frame_count_);
}

// Places one more window and moves the next hop_ finished frames into ready_.
// Returns false at the end of the song (never while looping).
bool PlaybackStream::produce_hop(double speed, bool metronome) {
  if (frame_count_ == 0) {
    return false;
  }

  // Wrapping here rather than after the advance also catches a loop set
  // while next_pos_ was already past its end. fmod keeps the fractional
  // phase, so the stretched loop length stays exact over many passes.
  if (looping_ && next_pos_ >= static_cast<double>(loop_end_)) {
    const auto start = static_cast<double>(loop_start_);
    next_pos_ = start + std::fmod(next_pos_ - start, static_cast<double>(loop_end_ - loop_start_));
  }
  if (!looping_ && next_pos_ >= static_cast<double>(frame_count_)) {
    return false;
  }

  const double hop_start = next_pos_;
  const auto nominal = static_cast<std::size_t>(std::min(hop_start, static_cast<double>(max_offset_)));

  std::size_t offset = nominal;
  if (!first_window_) {
    const std::size_t lo = tolerance_ > nominal ? 0 : nominal - tolerance_;
    const std::size_t hi = std::min(max_offset_, nominal + tolerance_);
    // Reference is the previous window's continuation: what would have come
    // next had we not jumped. After a loop wrap that's audio just past the
    // loop end, and the candidates sit near the loop start, so the search
    // picks the start offset that joins the two most smoothly. prev_offset_
    // <= max_offset_ keeps it in bounds.
    offset = best_offset(mono_, prev_offset_ + hop_, window_ - hop_, lo, hi);
  }

  const auto in = source_->samples();
  for (std::size_t i = 0; i < window_; ++i) {
    const float gain = hann_[i];
    weight_[i] += gain;
    for (std::size_t ch = 0; ch < channels_; ++ch) {
      accum_[i * channels_ + ch] += gain * in[(offset + i) * channels_ + ch];
    }
  }

  // Later windows start at hop_ or beyond, so the first hop_ frames are
  // final. Dividing out the summed window weight keeps the gain flat even
  // where coverage is partial, e.g. the first hop after a seek.
  for (std::size_t i = 0; i < hop_; ++i) {
    for (std::size_t ch = 0; ch < channels_; ++ch) {
      const std::size_t idx = i * channels_ + ch;
      ready_[idx] = weight_[i] > 0.0f ? accum_[idx] / weight_[i] : 0.0f;
    }
  }

  // Shift the remaining overlap down to frame 0 for the next window.
  const auto shift = static_cast<std::ptrdiff_t>(hop_ * channels_);
  std::copy(accum_.begin() + shift, accum_.end(), accum_.begin());
  std::fill(accum_.end() - shift, accum_.end(), 0.0f);
  std::copy(weight_.begin() + static_cast<std::ptrdiff_t>(hop_), weight_.end(), weight_.begin());
  std::fill(weight_.end() - static_cast<std::ptrdiff_t>(hop_), weight_.end(), 0.0f);

  // Metronome: a click already in progress carries over from the last hop;
  // a beat inside this hop's source range starts a new one.
  ready_beat_ = find_click_start(hop_start, speed);
  const std::size_t click_start = metronome ? ready_beat_ : hop_;
  for (std::size_t i = 0; i < hop_; ++i) {
    if (i == click_start) {
      click_pos_ = 0;
    }
    if (click_pos_ >= click_.size()) {
      continue;
    }
    const float click = click_[click_pos_++];
    for (std::size_t ch = 0; ch < channels_; ++ch) {
      float& sample = ready_[i * channels_ + ch];
      sample = std::clamp(sample + click, -1.0f, 1.0f);
    }
  }

  ready_len_ = hop_;
  ready_pos_ = 0;
  ready_source_ = hop_start;
  ready_speed_ = speed;
  next_pos_ = hop_start + static_cast<double>(hop_) * speed;
  prev_offset_ = offset;
  first_window_ = false;
  return true;
}

// Output frame within the hop starting at source frame `hop_start` where a
// click should start, or hop_ if no beat falls in the hop. The hop covers
// source [hop_start, hop_start + hop_ * speed); when that runs past the loop
// end, the overshoot is the start of the loop, which the next hop skips.
std::size_t PlaybackStream::find_click_start(double hop_start, double speed) const {
  const double hop_end = hop_start + static_cast<double>(hop_) * speed;
  double beat = -1.0;  // unwrapped source frame of the beat, if any

  const double first_end = looping_ ? std::min(hop_end, static_cast<double>(loop_end_)) : hop_end;
  auto it = std::lower_bound(beat_frames_.begin(), beat_frames_.end(), hop_start);
  if (it != beat_frames_.end() && *it < first_end) {
    beat = *it;
  }

  if (looping_ && hop_end > first_end) {
    const auto start = static_cast<double>(loop_start_);
    const double overshoot_end = std::min(start + (hop_end - first_end), first_end);
    it = std::lower_bound(beat_frames_.begin(), beat_frames_.end(), start);
    if (it != beat_frames_.end() && *it < overshoot_end) {
      beat = *it + (first_end - start);
    }
  }

  if (beat < 0.0) {
    return hop_;
  }
  const auto frame = static_cast<std::size_t>((beat - hop_start) / speed);
  return std::min(frame, hop_ - 1);
}

}  // namespace pocket

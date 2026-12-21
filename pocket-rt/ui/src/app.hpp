#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>

#include "pocket/audio_buffer.hpp"
#include "pocket/midi_input.hpp"
#include "pocket/player.hpp"
#include "pocket/tempo.hpp"
#include "pocket/timing.hpp"
#include "widgets.hpp"

// The header logo, owned by whoever loaded it. texture 0 means it didn't
// load, and the header is text only.
struct Logo {
  ImTextureID texture = 0;
  float aspect = 1.0f;  // width / height
};

// The whole app: the loaded song, the Player streaming it, and the window's
// contents. Call draw() once per frame.
class PocketApp {
 public:
  // display_font is the large font for headline numbers; null uses the
  // default font instead.
  PocketApp(ImFont* display_font, Logo logo);

  void draw();

  // Loads a song, unless one is playing. Also used for files dropped on the
  // window.
  void load_file(std::string path);

 private:
  // Where the trainer hears you.
  enum class Input { off, microphone, midi };

  // True from Play until the song ends or Stop, including while paused.
  bool has_active_session() const;
  std::span<const double> beats() const;  // empty if no tempo was found

  void load();
  void open_file_dialog();
  void play();
  void toggle_pause();
  void stop();

  std::optional<std::pair<std::size_t, std::size_t>> selection() const;  // ordered [lo, hi)
  void apply_loop();
  void set_speed(float speed);

  void select_input(Input input, std::string midi_device = {});
  void connect_midi();
  void poll_midi();
  void update_timing();
  void finish_calibration();

  void draw_header();
  void draw_source();
  void draw_waveform_card();
  void draw_playback();
  void draw_transport();
  void draw_trainer();
  void draw_input_selector();
  void draw_trainer_controls();
  void draw_trainer_stats();
  void large_text(const ImVec4& color, const char* text);

  ImFont* display_font_;
  Logo logo_;

  std::string path_;  // as typed, dropped or picked
  std::string load_error_;
  std::string play_error_;

  // The song. Declared before player_, which points into loaded_buffer_ and
  // so has to be destroyed first.
  std::optional<pocket::AudioBuffer> loaded_buffer_;
  double duration_seconds_ = 0.0;
  WaveformPeaks waveform_peaks_;
  std::optional<pocket::BeatGrid> beat_grid_;  // nullopt if no tempo was found

  std::optional<pocket::Player> player_;
  bool paused_ = false;

  // Where the last drag across the waveform started and ended, in frames.
  std::optional<std::size_t> selection_start_frame_;
  std::optional<std::size_t> selection_end_frame_;

  bool loop_enabled_ = false;
  bool click_track_enabled_ = false;
  bool count_in_enabled_ = false;  // read on Play and Resume
  float speed_ = 1.0f;
  float practice_bpm_ = 120.0f;  // always beat_grid_->bpm * speed_

  // Trainer
  Input input_ = Input::off;  // can't change while playing
  std::string midi_device_;   // name, when input_ is midi
  std::optional<pocket::MidiInput> midi_input_;  // nullopt if it isn't connected
  std::vector<std::string> midi_devices_;        // as listed when the menu opened
  std::vector<pocket::TimingEvent> midi_hits_;   // reused every frame
  float midi_level_ = 0.0f;  // last note's velocity, fading out
  int grid_index_ = 0;       // 1/4, 1/8, 1/16
  float sensitivity_ = 0.5f;
  float latency_ms_ = 0.0f;
  // Set when Play starts with an input, and kept after Stop so the results
  // stay readable.
  std::optional<pocket::TimingScorer> scorer_;
  std::optional<pocket::TimingScorer> calibration_;  // set while Calibrate runs
  std::optional<double> calibration_spread_ms_;
  std::vector<pocket::TimingEvent> timing_events_;  // reused every frame
};

#include "app.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <memory>

#include <imgui_stdlib.h>
#include <nfd.h>

#include "pocket/audio_file.hpp"
#include "pocket/error.hpp"
#include "pocket/io.hpp"

namespace {

constexpr float kMinSpeed = 0.25f;
constexpr float kMaxSpeed = 2.0f;
constexpr std::size_t kCountInBeats = 4;

constexpr std::size_t kCalibrationHits = 8;
// If the delay varies more than this from hit to hit, scores mean little.
constexpr double kUnsteadyLatencyMs = 15.0;
// An average offset beyond this counts as rushing or dragging.
constexpr double kTendencyMs = 10.0;
constexpr double kUnevenSpreadMs = 20.0;

constexpr ImVec2 kButtonSize(112.0f, 0.0f);
constexpr float kCardGap = 18.0f;
constexpr float kLogoHeight = 72.0f;
constexpr auto kMinLatencyMs = static_cast<float>(-pocket::kMaxEarlyMs);
constexpr float kMeterFadePerSecond = 3.0f;

struct NfdPathFree {
  void operator()(nfdu8char_t* path) const { NFD_FreePathU8(path); }
};

// Pasted paths often come with a stray space or newline.
std::string trim(const std::string& text) {
  const auto not_space = [](unsigned char c) { return std::isspace(c) == 0; };
  const auto first = std::find_if(text.begin(), text.end(), not_space);
  const auto last = std::find_if(text.rbegin(), text.rend(), not_space).base();
  return first < last ? std::string(first, last) : std::string();
}

// "12 ms late", "8 ms early" or "on the beat", for one hit.
std::string describe_offset(double offset_ms) {
  const long rounded = std::lround(offset_ms);
  if (rounded == 0) {
    return "on the beat";
  }
  return std::to_string(std::abs(rounded)) + (rounded > 0 ? " ms late" : " ms early");
}

const char* describe_tendency(const pocket::TimingStats& stats) {
  if (stats.mean_ms < -kTendencyMs) {
    return "rushing";
  }
  return stats.mean_ms > kTendencyMs ? "dragging" : "centered";
}

// One line on what to work on.
const char* timing_tip(const pocket::TimingStats& stats) {
  if (stats.mean_ms < -kTendencyMs) {
    return "You're rushing: let the beat come to you";
  }
  if (stats.mean_ms > kTendencyMs) {
    return "You're dragging: lean into the beat";
  }
  if (stats.spread_ms > kUnevenSpreadMs) {
    return "Uneven: loop a short section at 0.75x until it's tight";
  }
  return "In the pocket";
}

}  // namespace

PocketApp::PocketApp(ImFont* display_font, Logo logo) : display_font_(display_font), logo_(logo) {}

bool PocketApp::has_active_session() const {
  return player_.has_value() && !player_->finished();
}

std::span<const double> PocketApp::beats() const {
  return beat_grid_ ? std::span<const double>(beat_grid_->beat_seconds) : std::span<const double>();
}

// ---------------------------------------------------------------- Loading

void PocketApp::load_file(std::string path) {
  if (has_active_session()) {
    return;
  }
  path_ = std::move(path);
  load();
}

// Blocks the UI while the panel is open, which is fine: nothing is playing
// whenever the button is enabled.
void PocketApp::open_file_dialog() {
  nfdu8char_t* raw_path = nullptr;
  const nfdu8filteritem_t filter{"Audio", "wav,mp3"};
  const nfdresult_t result = NFD_OpenDialogU8(&raw_path, &filter, 1, nullptr);
  const std::unique_ptr<nfdu8char_t, NfdPathFree> path(raw_path);
  if (result == NFD_OKAY) {
    load_file(path.get());
  } else if (result == NFD_ERROR) {
    load_error_ = NFD_GetError();
  }
}

void PocketApp::load() {
  // Forget the old song. The Player goes first: its audio thread reads from
  // loaded_buffer_.
  stop();
  scorer_.reset();
  loaded_buffer_.reset();
  waveform_peaks_.clear();
  beat_grid_.reset();
  selection_start_frame_.reset();
  selection_end_frame_.reset();
  loop_enabled_ = false;
  load_error_.clear();
  play_error_.clear();

  const std::string path = trim(path_);
  const auto bytes = pocket::read_file(path);
  if (!bytes.ok()) {
    load_error_ = pocket::to_string(bytes.error());
    return;
  }
  auto audio = pocket::parse_audio_file(bytes.value(), path);
  if (!audio.ok()) {
    load_error_ = pocket::to_string(audio.error());
    return;
  }

  loaded_buffer_ = std::move(audio).value();
  duration_seconds_ =
      static_cast<double>(loaded_buffer_->frame_count()) / loaded_buffer_->sample_rate();
  waveform_peaks_ = compute_waveform_peaks(*loaded_buffer_);

  beat_grid_ = pocket::track_beats(*loaded_buffer_);
  if (beat_grid_) {
    practice_bpm_ = static_cast<float>(beat_grid_->bpm * speed_);
  } else {
    click_track_enabled_ = false;  // nothing to click along to
  }
}

// ---------------------------------------------------------------- Playback

void PocketApp::play() {
  if (!loaded_buffer_) {
    return;
  }
  stop();
  scorer_.reset();

  // Without beats there's nothing to score against, so don't open the mic.
  const bool listen = input_ == Input::microphone && beat_grid_.has_value();
  player_ = pocket::Player::create(*loaded_buffer_, beats(), listen);
  if (!player_) {
    play_error_ = "no audio output device available";
    return;
  }
  play_error_.clear();
  if (input_ == Input::midi) {
    connect_midi();  // again, in case it was unplugged since
  }

  player_->set_speed(speed_);
  player_->set_metronome(click_track_enabled_);
  apply_loop();
  player_->set_sensitivity(sensitivity_);
  if (beat_grid_ && (player_->listening() || midi_input_)) {
    scorer_.emplace(loaded_buffer_->sample_rate());
    scorer_->set_latency_ms(latency_ms_);
    scorer_->set_subdivision(1 << grid_index_);
  }
  if (count_in_enabled_) {
    player_->count_in(kCountInBeats);
  }
  player_->start();
}

void PocketApp::toggle_pause() {
  if (paused_) {
    if (count_in_enabled_) {
      player_->count_in(kCountInBeats);
    }
    player_->resume();
  } else {
    player_->pause();
  }
  paused_ = !paused_;
}

void PocketApp::stop() {
  player_.reset();
  paused_ = false;
  calibration_.reset();
}

std::optional<std::pair<std::size_t, std::size_t>> PocketApp::selection() const {
  if (!selection_start_frame_ || !selection_end_frame_ ||
      *selection_start_frame_ == *selection_end_frame_) {
    return std::nullopt;
  }
  return std::minmax(*selection_start_frame_, *selection_end_frame_);
}

void PocketApp::apply_loop() {
  if (!player_) {
    return;
  }
  const auto range = selection();
  if (loop_enabled_ && range) {
    player_->set_loop(range->first, range->second);
  } else {
    player_->clear_loop();
  }
}

// Speed and Practice BPM are two views of the same number.
void PocketApp::set_speed(float speed) {
  speed_ = std::clamp(speed, kMinSpeed, kMaxSpeed);
  if (beat_grid_) {
    practice_bpm_ = static_cast<float>(beat_grid_->bpm * speed_);
  }
  if (player_) {
    player_->set_speed(speed_);
  }
}

// ---------------------------------------------------------------- Trainer

void PocketApp::select_input(Input input, std::string midi_device) {
  if (input != input_ || midi_device != midi_device_) {
    // Each input has its own delay.
    latency_ms_ = 0.0f;
    calibration_spread_ms_.reset();
  }
  input_ = input;
  midi_device_ = std::move(midi_device);
  midi_input_.reset();
  midi_level_ = 0.0f;
  if (input_ == Input::midi) {
    connect_midi();
  }
}

// Finds the device by name, since port numbers change as devices come and go.
void PocketApp::connect_midi() {
  midi_input_.reset();
  const auto devices = pocket::MidiInput::list_ports();
  const auto device = std::find(devices.begin(), devices.end(), midi_device_);
  if (device != devices.end()) {
    midi_input_ = pocket::MidiInput::open(static_cast<unsigned>(device - devices.begin()));
  }
}

// Runs even when nothing plays, so the meter shows that the device works.
void PocketApp::poll_midi() {
  midi_hits_.clear();
  midi_level_ = std::max(0.0f, midi_level_ - kMeterFadePerSecond * ImGui::GetIO().DeltaTime);
  if (!midi_input_) {
    return;
  }
  for (const auto& [event, timestamp] : midi_input_->poll()) {
    if (event.type != pocket::NoteEventType::NoteOn) {
      continue;
    }
    midi_level_ = std::max(midi_level_, static_cast<float>(event.velocity) / 127.0f);
    if (has_active_session() && !paused_) {
      if (const auto frame = player_->frame_at(timestamp)) {
        midi_hits_.push_back({pocket::TimingEvent::Kind::hit, *frame});
      }
    }
  }
}

// Moves the beats and hits since the last frame to the scorer.
void PocketApp::update_timing() {
  poll_midi();
  if (!player_ || !scorer_) {
    return;
  }
  timing_events_.clear();
  player_->drain_timing(timing_events_);
  timing_events_.insert(timing_events_.end(), midi_hits_.begin(), midi_hits_.end());
  for (const auto& event : timing_events_) {
    scorer_->add(event);
    if (calibration_) {
      calibration_->add(event);
    }
  }
  if (calibration_ && calibration_->offsets_ms().size() >= kCalibrationHits) {
    finish_calibration();
  }
}

// Takes the latency from the calibration hits and restarts the score with it.
void PocketApp::finish_calibration() {
  const double beat_ms = 60000.0 / (beat_grid_->bpm * static_cast<double>(speed_));
  const auto estimate = pocket::estimate_latency(
      std::span(calibration_->offsets_ms()).first(kCalibrationHits), beat_ms);
  latency_ms_ = static_cast<float>(estimate.latency_ms);
  calibration_spread_ms_ = estimate.spread_ms;
  calibration_.reset();
  scorer_->reset();
  scorer_->set_latency_ms(latency_ms_);
}

// ---------------------------------------------------------------- Drawing

void PocketApp::draw() {
  update_timing();

  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport->WorkPos);
  ImGui::SetNextWindowSize(viewport->WorkSize);
  ImGui::Begin("Pocket", nullptr,
               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoCollapse);

  draw_header();
  draw_source();
  ImGui::Dummy(ImVec2(0.0f, kCardGap));
  draw_waveform_card();
  ImGui::Dummy(ImVec2(0.0f, kCardGap));
  draw_playback();
  ImGui::Dummy(ImVec2(0.0f, kCardGap));
  draw_transport();
  ImGui::Dummy(ImVec2(0.0f, kCardGap));
  draw_trainer();

  ImGui::End();
}

void PocketApp::large_text(const ImVec4& color, const char* text) {
  if (display_font_ != nullptr) {
    ImGui::PushFont(display_font_);
  }
  ImGui::TextColored(color, "%s", text);
  if (display_font_ != nullptr) {
    ImGui::PopFont();
  }
}

void PocketApp::draw_header() {
  if (logo_.texture != 0) {
    // Center the name on the logo, which is the taller of the two.
    const float row_top = ImGui::GetCursorPosY();
    ImGui::Image(logo_.texture, ImVec2(kLogoHeight * logo_.aspect, kLogoHeight));
    ImGui::SameLine(0.0f, 12.0f);
    const float text_height =
        display_font_ != nullptr ? display_font_->LegacySize : ImGui::GetTextLineHeight();
    ImGui::SetCursorPosY(row_top + (kLogoHeight - text_height) * 0.5f);
  }
  large_text(kColorAccent, "POCKET");

  ImGui::Dummy(ImVec2(0.0f, 14.0f));
  ImGui::Separator();
  ImGui::Dummy(ImVec2(0.0f, kCardGap));
}

void PocketApp::draw_source() {
  draw_section_label("SOURCE");
  const Card card("##source_card");

  ImGui::BeginDisabled(has_active_session());
  ImGui::SetNextItemWidth(-(2.0f * kButtonSize.x + 30.0f));
  const bool enter_pressed =
      ImGui::InputTextWithHint("##path", "path to .wav or .mp3 file, or drop one here", &path_,
                               ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::SameLine();
  const bool load_pressed = ImGui::Button("Load", kButtonSize);
  ImGui::SameLine();
  const bool open_pressed = ImGui::Button("Open...", kButtonSize);
  ImGui::EndDisabled();
  if (enter_pressed || load_pressed) {
    load();
  } else if (open_pressed) {
    open_file_dialog();
  }

  ImGui::Spacing();
  if (!load_error_.empty()) {
    ImGui::TextColored(kColorError, "%s", load_error_.c_str());
  } else if (!loaded_buffer_) {
    ImGui::TextColored(kColorTextMuted, "No file loaded");
  } else {
    large_text(kColorText, format_duration(duration_seconds_).c_str());
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(kColorTextMuted, "%u Hz   %u ch", loaded_buffer_->sample_rate(),
                       loaded_buffer_->channel_count());
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    if (beat_grid_) {
      ImGui::TextColored(kColorTextMuted, "%.1f BPM", beat_grid_->bpm);
    } else {
      ImGui::TextColored(kColorTextMuted, "tempo: unknown");
    }
  }
}

void PocketApp::draw_waveform_card() {
  draw_section_label("WAVEFORM");
  const Card card("##waveform_card");
  if (!loaded_buffer_) {
    ImGui::TextColored(kColorTextMuted, "No file loaded");
    return;
  }

  const std::size_t frame_count = loaded_buffer_->frame_count();
  std::optional<float> playhead_fraction;
  if (player_ && frame_count > 0) {
    playhead_fraction =
        static_cast<float>(player_->position_frames()) / static_cast<float>(frame_count);
  }
  const bool drag_ended =
      draw_waveform(waveform_peaks_, frame_count, duration_seconds_, beats(),
                    selection_start_frame_, selection_end_frame_, playhead_fraction);
  if (drag_ended) {
    // A click with no drag clears the selection, and with it the loop.
    if (!selection()) {
      loop_enabled_ = false;
    }
    apply_loop();
  }

  ImGui::Spacing();
  if (const auto range = selection()) {
    const double sample_rate = loaded_buffer_->sample_rate();
    ImGui::TextColored(kColorTextMuted, "%s - %s selected",
                       format_duration(static_cast<double>(range->first) / sample_rate).c_str(),
                       format_duration(static_cast<double>(range->second) / sample_rate).c_str());
  } else {
    ImGui::TextColored(kColorTextMuted, "Drag across the waveform to select a section to loop");
  }
}

// Everything here applies live, except Count-in.
void PocketApp::draw_playback() {
  const bool has_beats = beat_grid_.has_value();

  draw_section_label("PLAYBACK");
  const Card card("##playback_card");
  ImGui::BeginDisabled(!loaded_buffer_);

  ImGui::BeginDisabled(!has_beats);
  if (ImGui::Checkbox("Metronome", &click_track_enabled_) && player_) {
    player_->set_metronome(click_track_enabled_);
  }
  if (!has_beats) {
    tooltip("No detected tempo to click along to");
  }
  ImGui::SameLine();
  ImGui::Checkbox("Count-in", &count_in_enabled_);
  if (!has_beats) {
    tooltip("No detected tempo to click along to");
  }

  ImGui::SameLine();
  ImGui::SetNextItemWidth(100.0f);
  if (has_beats) {
    const auto bpm = static_cast<float>(beat_grid_->bpm);
    if (ImGui::DragFloat("Practice BPM", &practice_bpm_, 1.0f, bpm * kMinSpeed, bpm * kMaxSpeed,
                         "%.0f")) {
      set_speed(practice_bpm_ / bpm);
    }
  } else {
    float unused = 0.0f;
    ImGui::DragFloat("Practice BPM", &unused, 0.0f, 0.0f, 0.0f, "--");
    tooltip("Couldn't detect a tempo for this file");
  }
  ImGui::EndDisabled();

  ImGui::SetNextItemWidth(180.0f);
  if (ImGui::SliderFloat("Speed", &speed_, kMinSpeed, kMaxSpeed, "%.2fx")) {
    set_speed(speed_);
  }

  ImGui::SameLine(0.0f, 20.0f);
  const bool has_selection = selection().has_value();
  ImGui::BeginDisabled(!has_selection);
  if (ImGui::Checkbox("Loop", &loop_enabled_)) {
    apply_loop();
  }
  ImGui::EndDisabled();
  if (!has_selection) {
    tooltip("Drag across the waveform to select a section first");
  }

  ImGui::EndDisabled();
}

void PocketApp::draw_transport() {
  const bool session_active = has_active_session();

  ImGui::Separator();
  ImGui::Dummy(ImVec2(0.0f, 12.0f));

  ImGui::BeginDisabled(session_active || !loaded_buffer_);
  ImGui::PushStyleColor(ImGuiCol_Button, kColorAccent);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kColorAccentHover);
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, kColorAccentActive);
  ImGui::PushStyleColor(ImGuiCol_Text, kColorOnAccent);
  const bool play_pressed = ImGui::Button("Play", kButtonSize);
  ImGui::PopStyleColor(4);
  ImGui::EndDisabled();

  ImGui::BeginDisabled(!session_active);
  ImGui::SameLine();
  const bool pause_pressed = ImGui::Button(paused_ ? "Resume" : "Pause", kButtonSize);
  ImGui::SameLine();
  const bool stop_pressed = ImGui::Button("Stop", kButtonSize);
  ImGui::EndDisabled();

  if (play_pressed) {
    play();
  } else if (pause_pressed) {
    toggle_pause();
  } else if (stop_pressed) {
    stop();
  }

  ImGui::SameLine(0.0f, 24.0f);
  draw_transport_led(player_.has_value(), has_active_session(), paused_);

  if (player_) {
    const double elapsed_seconds =
        static_cast<double>(player_->position_frames()) / loaded_buffer_->sample_rate();
    ImGui::Dummy(ImVec2(0.0f, 10.0f));
    ImGui::TextColored(kColorTextMuted, "%s / %s", format_duration(elapsed_seconds).c_str(),
                       format_duration(duration_seconds_).c_str());
  }
  if (!play_error_.empty()) {
    ImGui::Dummy(ImVec2(0.0f, 6.0f));
    ImGui::TextColored(kColorError, "%s", play_error_.c_str());
  }
}

void PocketApp::draw_trainer() {
  draw_section_label("TRAINER");
  const Card card("##trainer_card");
  ImGui::BeginDisabled(!beat_grid_.has_value());

  draw_trainer_controls();

  ImGui::Spacing();
  if (player_ && input_ == Input::microphone && !player_->listening() && beat_grid_) {
    ImGui::TextColored(kColorError,
                       "Couldn't open the audio input. Check System Settings > Privacy & "
                       "Security > Microphone.");
  } else if (input_ == Input::midi && !midi_input_) {
    ImGui::TextColored(kColorError, "%s isn't connected. Plug it in and start the song again.",
                       midi_device_.c_str());
  }
  if (calibration_) {
    ImGui::TextColored(kColorAccent, "Calibrating: play along with the clicks... %zu/%zu",
                       calibration_->offsets_ms().size(), kCalibrationHits);
  } else if (calibration_spread_ms_ && *calibration_spread_ms_ > kUnsteadyLatencyMs) {
    ImGui::TextColored(kColorError,
                       "Your setup's delay wobbles by +-%.0f ms, so scores won't be reliable. "
                       "Bluetooth headphones do that: use wired ones or an audio interface.",
                       *calibration_spread_ms_);
  }

  draw_timing_bar(scorer_ ? std::span<const double>(scorer_->offsets_ms())
                          : std::span<const double>());
  ImGui::Spacing();
  draw_trainer_stats();

  ImGui::EndDisabled();
}

void PocketApp::draw_input_selector() {
  const char* current = "Off";
  if (input_ == Input::microphone) {
    current = "Microphone";
  } else if (input_ == Input::midi) {
    current = midi_device_.c_str();
  }

  ImGui::BeginDisabled(has_active_session());
  ImGui::SetNextItemWidth(170.0f);
  if (ImGui::BeginCombo("Input", current)) {
    if (ImGui::IsWindowAppearing()) {
      midi_devices_ = pocket::MidiInput::list_ports();
    }
    if (ImGui::Selectable("Off", input_ == Input::off)) {
      select_input(Input::off);
    }
    if (ImGui::Selectable("Microphone", input_ == Input::microphone)) {
      select_input(Input::microphone);
    }
    ImGui::SeparatorText("MIDI");
    if (midi_devices_.empty()) {
      ImGui::TextColored(kColorTextMuted, "No devices found");
    }
    for (std::size_t i = 0; i < midi_devices_.size(); ++i) {
      ImGui::PushID(static_cast<int>(i));  // two devices can share a name
      const bool selected = input_ == Input::midi && midi_devices_[i] == midi_device_;
      if (ImGui::Selectable(midi_devices_[i].c_str(), selected)) {
        select_input(Input::midi, midi_devices_[i]);
      }
      ImGui::PopID();
    }
    ImGui::EndCombo();
  }
  ImGui::EndDisabled();
  tooltip(beat_grid_ ? "Microphone is your default input in macOS Sound settings.\n"
                       "Wear headphones with it, or it hears the song.\n"
                       "MIDI takes the hits straight from an e-kit or keyboard."
                     : "No detected tempo to score against");
}

void PocketApp::draw_trainer_controls() {
  draw_input_selector();

  ImGui::SameLine(0.0f, 20.0f);
  ImGui::SetNextItemWidth(80.0f);
  if (ImGui::Combo("Grid", &grid_index_, "1/4\0" "1/8\0" "1/16\0") && scorer_) {
    scorer_->set_subdivision(1 << grid_index_);
  }

  ImGui::SameLine(0.0f, 20.0f);
  ImGui::SetNextItemWidth(120.0f);
  ImGui::BeginDisabled(input_ == Input::midi);
  if (ImGui::SliderFloat("Sensitivity", &sensitivity_, 0.0f, 1.0f, "%.2f") && player_) {
    player_->set_sensitivity(sensitivity_);
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::PushStyleColor(ImGuiCol_PlotHistogram, kColorLedOn);
  const float mic_level = player_ ? player_->input_level() : 0.0f;
  ImGui::ProgressBar(input_ == Input::midi ? midi_level_ : mic_level, ImVec2(70.0f, 0.0f), "");
  ImGui::PopStyleColor();
  tooltip("Input level");

  ImGui::SameLine(0.0f, 20.0f);
  ImGui::SetNextItemWidth(120.0f);
  if (ImGui::SliderFloat("Latency", &latency_ms_, kMinLatencyMs, 600.0f, "%.0f ms") && scorer_) {
    scorer_->set_latency_ms(latency_ms_);
  }

  ImGui::SameLine();
  const bool can_calibrate = scorer_ && has_active_session() && !paused_ && !calibration_;
  ImGui::BeginDisabled(!can_calibrate);
  if (ImGui::Button("Calibrate")) {
    calibration_.emplace(loaded_buffer_->sample_rate());
    calibration_spread_ms_.reset();
    // You calibrate by playing along with the clicks, so they have to be on.
    click_track_enabled_ = true;
    player_->set_metronome(true);
  }
  ImGui::EndDisabled();
  tooltip("While a song plays, play along with the metronome clicks for 8 beats\n"
          "to measure your setup's delay.");
}

void PocketApp::draw_trainer_stats() {
  if (!scorer_ || scorer_->offsets_ms().empty()) {
    ImGui::TextColored(kColorTextMuted,
                       input_ != Input::off
                           ? "Press Play and play along -- your hits show up here."
                           : "Choose an Input, then press Play and play along.");
    return;
  }

  const pocket::TimingStats stats = scorer_->stats();
  large_text(kColorText, describe_offset(scorer_->offsets_ms().back()).c_str());
  ImGui::TextColored(kColorTextMuted,
                     "Average %+.0f ms, %s     Consistency +-%.0f ms     On time %.0f%% of %zu hits",
                     stats.mean_ms, describe_tendency(stats), stats.spread_ms,
                     stats.on_time * 100.0, stats.count);

  const float reset_x = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - 70.0f;
  ImGui::TextColored(kColorAccent, "%s", timing_tip(stats));
  ImGui::SameLine(reset_x);
  if (ImGui::Button("Reset", ImVec2(70.0f, 0.0f))) {
    scorer_->reset();
  }
}

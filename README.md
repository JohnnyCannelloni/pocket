# Pocket

A practice tool for drummers and guitarists. Load a song, slow it down without
changing its pitch, play along, and see how far ahead of or behind the beat you
are, in milliseconds.

Written in C++20 for macOS.

## What it does

- **Loads** WAV (16-bit) and MP3 files: type a path, press Open, or drop a file
  on the window.
- **Changes speed** from 0.25× to 2× while the song plays, keeping the pitch. You
  can set it as a speed or as a practice BPM.
- **Finds the song's beats**, so the metronome follows the recording instead of a
  fixed tempo.
- **Loops** any section you drag across on the waveform.
- **Counts you in** with four clicks before Play and Resume.
- **Scores your timing** from a microphone, an audio interface or a MIDI device
  such as an e-kit. It shows whether each hit was early, late or on the beat, your
  average, and how consistent you are.

## Build and run

You need macOS, Apple Clang (from the Xcode command line tools), CMake 3.25 or
newer, and Ninja. CMake downloads the other dependencies the first time.

```sh
cd pocket-rt
cmake -S . -B build_release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build_release
./build_release/ui/pocket-rt
```

There's a short song to try in [`pocket-rt/demo/`](pocket-rt/demo/).

## Using the timing trainer

1. Choose an **Input**:
   - **Microphone** is the input selected in macOS Sound settings, which can be the
     built-in mic or an audio interface. The first time, macOS asks for microphone
     access.
   - **A MIDI device**, such as an e-kit or keyboard, is listed by name. It's more
     precise, because the hits don't have to be picked out of the sound.
2. Put on **wired headphones** and press **Play**. With speakers, the mic hears the
   song and scores it as your playing; with MIDI, wired speakers are fine. Bluetooth
   adds a long, uneven delay that makes scores unreliable with either input.
3. Press **Calibrate** and play along with the clicks for 8 beats. This measures
   your setup's delay so it isn't counted against you. Do it each time you open the
   app or change the input.
4. Play along. Set **Grid** to the smallest note you're playing: 1/4, 1/8 or 1/16.
   A hit within 20 ms of the beat counts as on time.

Notes less than 50 ms apart count as one hit, so chords score once.

If the mic misses quiet hits, raise **Sensitivity**. If its meter doesn't move at
all, check System Settings > Privacy & Security > Microphone. A MIDI device moves the
meter even when nothing is playing.

## How it works

The code is in [`pocket-rt/`](pocket-rt/), in two parts:

- [`engine/`](pocket-rt/engine/) does everything with audio: loading files,
  playback, beat tracking, hit detection and scoring.
- [`ui/`](pocket-rt/ui/) is the window, built with Dear ImGui. It uses the engine
  only through the headers in `engine/include/pocket/`.

While a song plays, the audio thread stretches it 10 ms at a time using WSOLA,
which overlaps short slices of the song and lines them up so the joins can't be
heard. That's why speed, loop and metronome changes are heard right away. The
audio thread never allocates memory, takes a lock or touches a file. The UI
passes it settings through atomics.

With the microphone, input and output share one audio device callback, so beats and
hits are timed on the same clock. The audio thread queues both, and the UI thread
compares them. MIDI notes arrive on their own thread, stamped with the system time.
Each audio callback records how that lines up with its frame count, which places the
notes on the same clock as the beats.

It uses miniaudio (audio), dr_mp3 (MP3), RtMidi (MIDI), Dear ImGui and GLFW (UI),
nativefiledialog-extended (the Open panel), stb_image (the logo) and Catch2
(tests).

## Development

Use a Debug build for development. It runs with the address and undefined
behavior sanitizers, so it's too slow for comfortable listening.

```sh
cd pocket-rt
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

Add `-DPOCKET_BUILD_UI=OFF` to build only the engine and its tests.

Two small command-line tools are built as well:

```sh
./build/engine/pocket_engine_cli <file> [bpm] [speed]   # play a file, with clicks at a fixed bpm
./build/engine/pocket_midi_probe [port]                 # print notes from a MIDI device
```

## Not done yet

- There's no installable app. It has to be built from source, and it loads its logo
  from the source folder.
- Calibration isn't saved between launches.

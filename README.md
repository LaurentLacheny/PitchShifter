# Polyphonic Octaver – POG3-style

A real-time polyphonic pitch shifter written in C++17, inspired by the **Electro-Harmonix POG3**.  
Runs on **Windows** (dev/test) and targets **Raspberry Pi 5** (embedded).

---

## Features

| Feature | Details |
|---|---|
| **6 voices** | Dry, −2 oct, −1 oct, +5th, +1 oct, +2 oct |
| **Per-voice level** | Independent mix for each voice + master volume |
| **Swell / Attack** | Slow-rise gate on pitched voices (0 – 4 s) |
| **Detune** | Coming soon |
| **Multimode filter** | 2nd-order biquad LP / HP / BP with Q and envelope modulation |
| **2 algorithms** | Phase Vocoder (FFTW3) and ERB-PS2 (band-shift, near-zero latency) |
| **Debug mode** | Real-time display of CPU load and latency |
| **Input** | WAV file (PCM 16/24/32-bit, IEEE float 32) |
| **Output** | Default audio device via PortAudio |

---

## Algorithms

### Phase Vocoder (`--algo pv`, default)

STFT-based pitch shifter using FFTW3 single-precision.

- Hann window → FFT → instantaneous frequency estimation → bin remapping → IFFT → overlap-add
- Algorithmic latency: `(fftSize − hopSize) / sampleRate`  → **~16 ms** at 1024/256 @ 48 kHz
- Best polyphonic quality; ideal for chords

### ERB-PS2 (`--algo erb`)

Bank of **80 complex band-pass filters** spaced on the ERB scale (60 – 1700 Hz).

Each band extracts an analytic signal `z = r·e^(jφ)`.  
Octave shifts are performed by **phase scaling** (E. Thuillier, 2016):

| Voice | Ratio g | Formula |
|---|---|---|
| +1 oct | 2 | `(a²−b²) / r` |
| +2 oct | 4 | `2·up1² / r − r` |
| +5th | 3/2 | `sign · (a·cos(φ/2) − b·sin(φ/2))` |
| −1 oct | 1/2 | `sign · (a·cos(φ/2) + b·sin(φ/2))` |
| −2 oct | 1/4 | half-angle of down1 |

No FFT, no latency window → **algorithmic latency ≈ 0**.  
Slightly smoother on clean single notes; phase vocoder preferred for dense chords.

**References:**
- A. J. Noga – *Complex Band-Pass Filters for Analytic Signal Generation* (ADA395963)
- E. Thuillier – *Real-Time Polyphonic Octave Doubling for the Guitar* (2016)
- S. Schulteis – [terrarium-poly-octave](https://github.com/schult/terrarium-poly-octave) (MIT)

---

## Project structure

```
Pitch Shifter/
├── CMakeLists.txt
├── vcpkg.json
└── src/
    ├── Parameters.h          – parameter struct, voice enum, algorithm enum
    ├── WavReader.h/.cpp      – WAV file reader (PCM 16/24/32, float32)
    ├── PhaseVocoder.h/.cpp   – STFT phase vocoder (FFTW3f)
    ├── ErbPitchShifter.h/.cpp– ERB-PS2 band-shift engine
    ├── MultimodeFilter.h/.cpp– biquad filter (LP / HP / BP)
    ├── VoiceProcessor.h/.cpp – 6-voice mixer + swell + filter
    ├── AudioEngine.h/.cpp    – PortAudio wrapper
    └── main.cpp              – CLI entry point
```

---

## Dependencies

| Library | Version | Role |
|---|---|---|
| [PortAudio](https://www.portaudio.com/) | 19.7 | Real-time audio I/O |
| [FFTW3](https://www.fftw.org/) | 3.3.11 | FFT (single-precision) |

Both are managed by **vcpkg** (declared in `vcpkg.json`).

---

## Build – Windows

### Prerequisites

- Visual Studio 2022 (Desktop C++ workload)
- CMake ≥ 3.20
- Git

### Steps

```powershell
# 1. Clone vcpkg (once)
git clone https://github.com/microsoft/vcpkg
.\vcpkg\bootstrap-vcpkg.bat

# 2. Configure
$toolchain = "$PWD\vcpkg\scripts\buildsystems\vcpkg.cmake"
cmake -B build "-DCMAKE_TOOLCHAIN_FILE=$toolchain"

# 3. Build
cmake --build build --config Release

# 4. (Optional) Copy DLLs next to the exe
Copy-Item vcpkg_installed\x64-windows\bin\*.dll build\Release\
```

The executable is `build\Release\PitchShifter.exe`.

---

## Usage

```
PitchShifter.exe --input <file.wav> [options]

Voice levels  [0.0 .. 1.0]:
  --dry    <v>   Dry level              (default 0.8)
  --sub2   <v>   -2 octaves level       (default 0.0)
  --sub1   <v>   -1 octave level        (default 0.5)
  --fifth  <v>   +5th level             (default 0.0)
  --oct1   <v>   +1 octave level        (default 0.5)
  --oct2   <v>   +2 octaves level       (default 0.0)
  --master <v>   Master volume          (default 0.8)

Effects:
  --attack  <s>  Swell attack time (s)  (default 0.005 ≈ no swell)

Filter:
  --fc    <Hz>   Filter cutoff Hz       (default 18000)
  --fq    <v>    Filter Q               (default 0.707)
  --fmode <m>    Filter mode: lp|hp|bp  (default lp)
  --fenv  <v>    Envelope → cutoff amt  (default 0.0)

Phase vocoder:
  --fft   <N>    FFT size (power of 2)  (default 1024)
  --hop   <N>    Hop size               (default 256)

Algorithm:
  --algo  <a>    pv  = Phase Vocoder (default)
                 erb = ERB-PS2 band-shift (near-zero latency)

Misc:
  --debug        Enable real-time debug display
  --help         Show this help

Interactive (while running):
  q / Q          Quit
  d / D          Toggle debug display
```

### Examples

```powershell
# POG3-style: sub-octave + dry + octave up
.\build\Release\PitchShifter.exe --input guitar.wav --dry 0.7 --sub1 0.5 --oct1 0.6 --debug

# ERB-PS2, near-zero latency
.\build\Release\PitchShifter.exe --input guitar.wav --algo erb --sub1 0.5 --oct1 0.6 --debug

# Swell effect (2 s attack)
.\build\Release\PitchShifter.exe --input guitar.wav --oct1 0.8 --attack 2.0

# Organ-style: all voices
.\build\Release\PitchShifter.exe --input guitar.wav --sub2 0.3 --sub1 0.6 --dry 0.5 --fifth 0.4 --oct1 0.7 --oct2 0.3
```

---

## Algorithm latency comparison

| Algorithm | FFT / hop | Algo latency | Best for |
|---|---|---|---|
| Phase Vocoder | 1024 / 256 | ~16 ms | Chords, pads |
| Phase Vocoder | 512 / 128 | ~8 ms | Faster response |
| ERB-PS2 | – | ~0 ms | Single notes, low latency |

Total latency = algorithmic latency + PortAudio output latency (~2–5 ms).

---

## Roadmap

- [ ] Raspberry Pi 5 target (ALSA / JACK)
- [ ] GUI (ImGui or Qt) for real-time parameter control
- [ ] Detune / spread effect
- [ ] ASIO support (Windows, ultra-low latency)
- [ ] Benchmark: ERB-PS2 vs Phase Vocoder CPU comparison (RPi 5)

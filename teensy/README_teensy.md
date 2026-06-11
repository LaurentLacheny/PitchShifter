# PolyphonicOctaver – Teensy 4.1

POG3-inspired polyphonic pitch shifter for Teensy 4.1 with touchscreen HMI.

---

## Hardware

| Component | Part |
|-----------|------|
| MCU | Teensy 4.1 (Cortex-M7 @ 600 MHz) |
| Audio codec | Teensy Audio Shield (SGTL5000) |
| Display | ILI9341 SPI TFT 320×240 |
| Touch | XPT2046 resistive touch |
| Encoders | 2× rotary encoder with push button |
| Foot switches | 2× momentary SPST (normally open) |

### Pin Assignments

| Signal | Teensy 4.1 Pin |
|--------|---------------|
| TFT CS | 9 |
| TFT DC | 10 |
| TFT MOSI/SCK/MISO | 11 / 13 / 12 (SPI0) |
| Touch CS | 4 |
| Touch IRQ | 3 |
| Encoder 1 A/B | 24 / 25 |
| Encoder 1 button | 28 |
| Encoder 2 A/B | 26 / 27 |
| Encoder 2 button | 29 |
| Foot switch 1 (Bypass) | 30 |
| Foot switch 2 (Preset+) | 31 |
| Audio I2S | Audio Shield standard pins |

> All buttons/switches wired between pin and GND; INPUT_PULLUP is used.

---

## Required Libraries

Install via Arduino Library Manager (or copy into `~/Documents/Arduino/libraries/`):

| Library | Author | Min Version |
|---------|--------|-------------|
| `ILI9341_t3` | Paul Stoffregen | built-in Teensyduino |
| `ILI9341_t3_Controls` | Kris Kasprzak | 8.0 |
| `XPT2046_Touchscreen` | Paul Stoffregen | 1.4 |
| `RotaryEncoder` | Matthias Hertel | 1.5 |
| `Bounce2` | Thomas Ouellet Fredericks | 2.7 |
| `Audio` | Paul Stoffregen | built-in Teensyduino |

---

## Compiling

1. Install **Teensyduino** (includes Teensy board support for Arduino IDE or PlatformIO).
2. Select **Board: Teensy 4.1**, **CPU Speed: 600 MHz**, **USB: Serial**.
3. Open `PolyphonicOctaver.ino` and upload.

### PlatformIO (alternative)

```ini
[env:teensy41]
platform  = teensy
board     = teensy41
framework = arduino
lib_deps  =
    kasprzak/ILI9341_t3_Controls@^8.0
    paulstoffregen/XPT2046_Touchscreen@^1.4
    mathertel/RotaryEncoder@^1.5.3
    thomasfredericks/Bounce2@^2.71
```

---

## UI Layout

```
┌────────────────────────────────────────────────────────────────┐
│  01: Cathedral                                      [ENC1 ▲▼] │  ← preset bar
├────────────────────────────────────────┬───────────────────────┤
│  DRY   -2    -1  +5th   +1    +2  MSTR│  ATK    FC    Q   ENV │
│   │     │     │    │     │     │    │  │   │     │     │    │  │
│   │     │     │    │     │     │    │  │   │     │     │    │  │  ← touch sliders
│   │     │     │    │     │     │    │  │   │     │     │    │  │
│  DRY   -2    -1  +5th   +1    +2  MSTR│  ATK    FC    Q   ENV │
├────────────────────────────────────────┴───────────────────────┤
│  DETUNE [────────────]   SPREAD [───────────]  FMODE:LP        │  ← strip
├────────────────────────────────────────────────────────────────┤
│  ●FS1: BYPASS OFF    PRESET: ◄ 1/8 ►   FS2: PRESET+          │  ← footer
└────────────────────────────────────────────────────────────────┘
```

### Controls

| Control | Action |
|---------|--------|
| ENC1 rotate | Navigate presets (default) OR select parameter (when in PARAM mode) |
| ENC1 press | Toggle between PRESET mode and PARAM mode |
| ENC2 rotate | Edit currently selected parameter value |
| ENC2 press | Save current parameter values to active preset slot |
| FS1 (foot) | Toggle bypass (dry signal only) |
| FS2 (foot) | Step to next preset |
| Touch sliders | Adjust any parameter directly |

---

## Presets

8 presets are stored in Teensy 4.1 EEPROM (emulated, 4284 bytes available; 8 × 64 = 512 bytes used).

| # | Default Name | Character |
|---|-------------|-----------|
| 1 | Cathedral | Sub -1oct + Oct +1, long swell, LP filter |
| 2 | POG Bass | Sub -2oct + -1oct, tight attack |
| 3 | Octave Up | +1oct + +2oct |
| 4 | Fifth Harm | +5th only |
| 5 | Sub Drone | Sub voices, slow swell, LP filter |
| 6 | Full Stack | All voices |
| 7 | Swell Pads | Mid voices, slow swell |
| 8 | User | Blank user preset |

To save edits: adjust any slider/encoder, then **press ENC2 button** to write to EEPROM.

---

## Algorithm

Uses **ERB-PS2** (Erb-scale complex BPF bank, 80 bands):

- Near-zero latency (~1–2 ms vs ~20 ms for Phase Vocoder)
- 80 complex bandpass filters on ERB scale (20 Hz – 20 kHz)
- Per-band analytic signal (a + jb), phase scaling per voice:
  - **+1 oct**: `(a²−b²)/r`
  - **+2 oct**: `2·up1²/r − r`
  - **+5th**: `√r · cos(φ/2)`
  - **−1 oct**: half-angle rotation of input
  - **−2 oct**: half-angle applied twice
- Swell effect: gate-reset + linear ramp on pitched voices

No FFTW3 or external DSP library required; uses CMSIS-DSP `arm_math.h` (built into Teensyduino).

---

## File Structure

```
teensy/
├── PolyphonicOctaver.ino   ← main sketch
├── Pins.h                  ← hardware pin definitions
├── TeensyParams.h          ← parameter structs, presets defaults
├── PresetManager.h         ← EEPROM preset save/load
├── ErbOctaver.h            ← ERB-PS2 AudioStream
├── Display.h               ← ILI9341 UI (POG3 style)
└── README_teensy.md
```

---

## Wiring Notes

- The **ILI9341 TFT** and **Audio Shield** both use SPI. They share MOSI/SCK/MISO (pins 11/13/12) but have separate CS lines — this is fine as Teensy 4.1 supports multiple SPI peripherals on the same bus.
- Use **4.7 kΩ pull-up resistors** on ENC1_BTN, ENC2_BTN, FS1, FS2 if not using INPUT_PULLUP (already configured in code).
- Audio shield must be stacked below Teensy 4.1 on standard header pins.

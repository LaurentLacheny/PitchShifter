// ============================================================
//  PolyphonicOctaver – Teensy 4.1
//
//  A POG3-inspired polyphonic pitch shifter with:
//    - 6 voices: DRY, -2oct, -1oct, +5th, +1oct, +2oct
//    - ERB-PS2 algorithm (near-zero latency, no FFTW3)
//    - ILI9341 touchscreen (320×240, POG3-style UI)
//    - XPT2046 touch controller
//    - 2× rotary encoder + push button
//    - 2× foot switch (bypass / preset+)
//    - 8 presets in EEPROM
//
//  Libraries required (install via Arduino Library Manager or
//  copy into Teensy libraries folder):
//    - ILI9341_t3          (Teensy core – already included)
//    - ILI9341_t3_Controls (KrisKasprzak v8.0+)
//    - XPT2046_Touchscreen (Paul Stoffregen)
//    - RotaryEncoder       (Matthias Hertel)
//    - Bounce2             (Thomas Ouellet Fredericks)
//    - Audio               (Teensy core)
//
//  Hardware: Teensy 4.1 + Teensy Audio Shield (SGTL5000)
// ============================================================

#include <Audio.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <SerialFlash.h>
#include <ILI9341_t3.h>
#include <ILI9341_t3_Controls.h>
#include <XPT2046_Touchscreen.h>
#include <RotaryEncoder.h>
#include <Bounce2.h>

#include "Pins.h"
#include "TeensyParams.h"
#include "PresetManager.h"
#include "ErbOctaver.h"
#include "Display.h"

// ============================================================
//  Teensy Audio pipeline:
//    AudioInputI2S → ErbOctaver → AudioOutputI2S (stereo)
// ============================================================
AudioInputI2S    audioIn;
ErbOctaver       octaver;
AudioOutputI2S   audioOut;

AudioConnection  patchIn   (audioIn,  0, octaver,   0);
AudioConnection  patchOutL (octaver,  0, audioOut,  0);
AudioConnection  patchOutR (octaver,  0, audioOut,  1);

AudioControlSGTL5000 codec;

// ============================================================
//  Display objects
// ============================================================
ILI9341_t3        tft(TFT_CS, TFT_DC);
XPT2046_Touchscreen touchCtrl(TOUCH_CS, TOUCH_IRQ);
Display           display(tft, touchCtrl);

// ============================================================
//  Encoders
// ============================================================
RotaryEncoder enc1(ENC1_A, ENC1_B, RotaryEncoder::LatchMode::FOUR3);
RotaryEncoder enc2(ENC2_A, ENC2_B, RotaryEncoder::LatchMode::FOUR3);
int enc1LastPos = 0;
int enc2LastPos = 0;

// ============================================================
//  Buttons & foot switches
// ============================================================
Bounce2::Button btnEnc1 = Bounce2::Button();
Bounce2::Button btnEnc2 = Bounce2::Button();
Bounce2::Button btnFS1  = Bounce2::Button();   // bypass
Bounce2::Button btnFS2  = Bounce2::Button();   // preset +1

// ============================================================
//  Application state
// ============================================================
PresetManager  presets;
TeensyParams   params;
bool           bypass       = false;

// Encoder 1 mode: 0 = navigate presets, 1 = select parameter
static constexpr int ENC1_MODE_PRESET = 0;
static constexpr int ENC1_MODE_PARAM  = 1;
int enc1Mode = ENC1_MODE_PRESET;

// Currently highlighted parameter (encoder 2 edits)
// 0-5: voice levels,  6: master,  7: attack,  8: fc,  9: q, 10: env, 11: detune, 12: spread
int selectedParam = 0;
static constexpr int NUM_PARAMS = 13;

// ---- Helper: apply current params → octaver (called after any change) ----
void applyParams()
{
    if (bypass) {
        // Bypass: only dry, all pitched voices at 0
        TeensyParams bp = params;
        for (int v = 1; v < NUM_VOICES; v++) bp.voiceLevel[v] = 0.0f;
        bp.voiceLevel[VOICE_DRY] = 1.0f;
        bp.masterVolume = params.masterVolume;
        octaver.setParams(bp);
    } else {
        octaver.setParams(params);
    }
}

// ---- Map encoder delta → param value delta ----
float paramDelta(int paramIdx, int encDelta)
{
    // Scale delta so one notch = reasonable change
    switch (paramIdx) {
        case  0: case 1: case 2: case 3: case 4: case 5:
            return encDelta * 0.01f;                   // voice level  ±1%
        case  6: return encDelta * 0.01f;              // master vol
        case  7: return encDelta * 0.005f;             // attack time
        case  8: return encDelta * 500.0f;             // filter cutoff (Hz)
        case  9: return encDelta * 0.1f;               // Q
        case 10: return encDelta * 0.01f;              // filter env
        case 11: return encDelta * 0.005f;             // detune
        case 12: return encDelta * 0.01f;              // spread
        default: return 0.0f;
    }
}

void adjustParam(int paramIdx, int encDelta)
{
    float d = paramDelta(paramIdx, encDelta);
    switch (paramIdx) {
        case  0: case 1: case 2: case 3: case 4: case 5:
            params.voiceLevel[paramIdx] = constrain(params.voiceLevel[paramIdx] + d, 0.0f, 1.0f);
            display.updateSlider(paramIdx, params.voiceLevel[paramIdx]);
            break;
        case  6:
            params.masterVolume = constrain(params.masterVolume + d, 0.0f, 1.0f);
            display.updateSlider(6, params.masterVolume);
            break;
        case  7:
            params.attackTime = constrain(params.attackTime + d, 0.001f, 2.0f);
            display.updateSlider(7, params.attackTime / 2.0f);
            break;
        case  8:
            params.filterCutoff = constrain(params.filterCutoff + d, 20.0f, 20000.0f);
            display.updateSlider(8, params.filterCutoff / 20000.0f);
            break;
        case  9:
            params.filterQ = constrain(params.filterQ + d, 0.5f, 8.0f);
            display.updateSlider(9, params.filterQ / 8.0f);
            break;
        case 10:
            params.filterEnvAmt = constrain(params.filterEnvAmt + d, 0.0f, 1.0f);
            display.updateSlider(10, params.filterEnvAmt);
            break;
        case 11:
            params.detuneAmount = constrain(params.detuneAmount + d, -1.0f, 1.0f);
            display.updateSlider(11, (params.detuneAmount + 1.0f) * 0.5f);
            break;
        case 12:
            params.detuneSpread = constrain(params.detuneSpread + d, 0.0f, 1.0f);
            display.updateSlider(12, params.detuneSpread);
            break;
    }
    applyParams();
}

// ============================================================
//  setup()
// ============================================================
void setup()
{
    Serial.begin(115200);

    // --- Audio ---
    AudioMemory(20);
    codec.enable();
    codec.volume(0.8f);
    codec.inputSelect(AUDIO_INPUT_LINEIN);
    codec.lineInLevel(5);           // 0-15, 5 is default
    codec.adcHighPassFilterDisable();

    octaver.begin(AUDIO_SAMPLE_RATE_EXACT);

    // --- Presets & params ---
    presets.begin();
    presets.applyTo(params);
    applyParams();

    // --- Display ---
    display.begin();
    display.drawPreset(params, presets.current().name, presets.currentIndex());

    // --- Encoders ---
    enc1.setPosition(presets.currentIndex());
    enc1LastPos = presets.currentIndex();
    enc2LastPos = 0;

    // --- Buttons ---
    btnEnc1.attach(ENC1_BTN, INPUT_PULLUP);
    btnEnc1.interval(10);
    btnEnc1.setPressedState(LOW);

    btnEnc2.attach(ENC2_BTN, INPUT_PULLUP);
    btnEnc2.interval(10);
    btnEnc2.setPressedState(LOW);

    btnFS1.attach(FS1_PIN, INPUT_PULLUP);
    btnFS1.interval(20);
    btnFS1.setPressedState(LOW);

    btnFS2.attach(FS2_PIN, INPUT_PULLUP);
    btnFS2.interval(20);
    btnFS2.setPressedState(LOW);

    Serial.println("PolyphonicOctaver ready.");
}

// ============================================================
//  loop()
// ============================================================
void loop()
{
    // ---- Update debouncers ----
    btnEnc1.update();
    btnEnc2.update();
    btnFS1.update();
    btnFS2.update();

    // ---- Encoder ticks ----
    enc1.tick();
    enc2.tick();

    // ---- Encoder 1: preset navigation OR parameter selection ----
    {
        int newPos = enc1.getPosition();
        int delta  = newPos - enc1LastPos;
        if (delta != 0) {
            enc1LastPos = newPos;
            if (enc1Mode == ENC1_MODE_PRESET) {
                // Navigate presets
                if (delta > 0) presets.next();
                else           presets.prev();
                presets.applyTo(params);
                applyParams();
                display.drawPreset(params, presets.current().name, presets.currentIndex());
            } else {
                // Navigate selected parameter
                selectedParam = (selectedParam + delta + NUM_PARAMS) % NUM_PARAMS;
                // Refresh highlight – simple: just redraw top bar with param name
                display.drawTopBar(presets.current().name, presets.currentIndex());
                display.highlightParam(selectedParam, true);
            }
        }
    }

    // ---- Encoder 1 button: toggle mode ----
    if (btnEnc1.pressed()) {
        enc1Mode = (enc1Mode == ENC1_MODE_PRESET) ? ENC1_MODE_PARAM : ENC1_MODE_PRESET;
        // Visual feedback: highlight border
        if (enc1Mode == ENC1_MODE_PARAM) {
            display.highlightParam(selectedParam, true);
        } else {
            display.highlightParam(selectedParam, false);
        }
    }

    // ---- Encoder 2: edit selected parameter ----
    {
        int newPos = enc2.getPosition();
        int delta  = newPos - enc2LastPos;
        if (delta != 0) {
            enc2LastPos = newPos;
            adjustParam(selectedParam, delta);
        }
    }

    // ---- Encoder 2 button: save current preset ----
    if (btnEnc2.pressed()) {
        presets.saveFrom(params);
        // Flash preset name green briefly (visual confirmation)
        display.drawTopBar(presets.current().name, presets.currentIndex());
    }

    // ---- Foot switch 1: bypass toggle ----
    if (btnFS1.pressed()) {
        bypass = !bypass;
        applyParams();
        display.drawBypassIndicator(bypass);
    }

    // ---- Foot switch 2: next preset ----
    if (btnFS2.pressed()) {
        presets.next();
        presets.applyTo(params);
        applyParams();
        display.drawPreset(params, presets.current().name, presets.currentIndex());
    }

    // ---- Touch: sliders ----
    if (display.processTouch(params)) {
        applyParams();
    }

    // ---- Debug CPU print every 2 seconds ----
    static elapsedMillis debugTimer;
    if (debugTimer > 2000) {
        debugTimer = 0;
        Serial.printf("CPU: %.1f%%  Mem: %d blocks free  Preset: %s  Bypass: %s\n",
                       AudioProcessorUsage(),
                       AudioMemoryUsage(),
                       presets.current().name,
                       bypass ? "ON" : "OFF");
    }
}

#pragma once
// ============================================================
//  Display.h  –  POG3-style UI on ILI9341 (320×240 landscape)
//
//  Layout (landscape, rotation 3):
//
//  ┌─────────────────────────────────────────────────────────┐ y=0
//  │  POG III  ◄ Preset 1: Cathedral ►  [ENC1=PRESET]       │ y=0..19
//  ├─────────────────────────────────────┬───────────────────┤ y=20
//  │ DRY  -2   -1  +5th  +1   +2   MSTR │  ATK  FC  Q  ENV  │
//  │  |    |    |    |    |    |    |    │   |   |   |   |   │ y=20..155
//  │ (6 voice faders + master vol)       │  (4 param faders) │
//  │ [0]  [1]  [2]  [3]  [4]  [5]  [M]  │  [A] [FC][Q][ENV] │
//  ├─────────────────────────────────────┴───────────────────┤ y=156
//  │  DET [──────]  SPR [──────]  FMODE:[LP]  ALGO:[ERB]     │ y=156..190
//  ├─────────────────────────────────────────────────────────┤ y=191
//  │  ◉ FS1:BYPASS          PRESET: ◄ 1 ►         ◉ FS2:+1  │ y=191..239
//  └─────────────────────────────────────────────────────────┘
//
//  Touch: voice faders + param faders + detune/spread sliders
//  Encoder 1: preset up/down  (when ENC1 mode = PRESET)
//             parameter navigation (when mode = PARAM)
//  Encoder 2: value edit of selected parameter
// ============================================================
#include <ILI9341_t3.h>
#include <ILI9341_t3_Controls.h>
#include <XPT2046_Touchscreen.h>
#include "Pins.h"
#include "TeensyParams.h"
#include "PresetManager.h"

// ---- Colour palette (RGB565) ----
static constexpr uint16_t C_BLACK    = 0x0000;
static constexpr uint16_t C_WHITE    = 0xFFFF;
static constexpr uint16_t C_DARKGREY = 0x2104;
static constexpr uint16_t C_GREY     = 0x6B6D;
static constexpr uint16_t C_RED      = 0xF800;
static constexpr uint16_t C_DKRED    = 0x7800;
static constexpr uint16_t C_ORANGE   = 0xFCC0;
static constexpr uint16_t C_GREEN    = 0x07E0;
static constexpr uint16_t C_DKGREEN  = 0x03A0;
static constexpr uint16_t C_CYAN     = 0x07FF;
static constexpr uint16_t C_YELLOW   = 0xFFE0;

// ---- Slider style ----
static constexpr uint16_t SL_TRACK   = C_DARKGREY;
static constexpr uint16_t SL_FILL    = C_RED;       // POG3 red
static constexpr uint16_t SL_HANDLE  = C_WHITE;

// ---- Layout constants ----
// Voice fader column positions (7 sliders: 6 voices + master)
static constexpr int VOICE_COUNT    = 7;            // +1 for master
static constexpr int VOICE_SLIDER_X[VOICE_COUNT] = { 5, 36, 67, 98, 129, 160, 196 };
static constexpr int VOICE_SLIDER_Y  = 32;
static constexpr int VOICE_SLIDER_H  = 105;         // height of travel
static constexpr int VOICE_SLIDER_W  = 11;          // lane width

// Right panel: ATK, FC, Q, ENV (vertical sliders)
static constexpr int RPANEL_X[4]     = { 233, 252, 271, 290 };
static constexpr int RPANEL_Y        = 32;
static constexpr int RPANEL_H        = 105;
static constexpr int RPANEL_W        = 11;

// Bottom controls strip
static constexpr int STRIP_Y         = 156;
static constexpr int STRIP_H         = 34;

// Footer
static constexpr int FOOTER_Y        = 191;

// ---- Encoder display positions ----
static constexpr int ENC_LABEL_X     = 210;
static constexpr int ENC_LABEL_Y     = 2;

// ============================================================
class Display {
public:
    Display(ILI9341_t3& tft, XPT2046_Touchscreen& touch)
        : tft_(tft), touch_(touch)
    {}

    void begin()
    {
        tft_.begin();
        tft_.setRotation(3);
        tft_.fillScreen(C_BLACK);

        touch_.begin();
        touch_.setRotation(1);

        initSliders();
        drawStaticLayout();
    }

    // Full redraw when a new preset is loaded
    void drawPreset(const TeensyParams& p, const char* presetName, int presetIdx)
    {
        // Update internal copies
        params_ = p;

        drawTopBar(presetName, presetIdx);
        for (int v = 0; v < NUM_VOICES; v++)
            voiceSlider_[v]->draw((int)(p.voiceLevel[v] * 127));
        masterSlider_.draw((int)(p.masterVolume * 127));
        atkSlider_.draw(attackToSlider(p.attackTime));
        fcSlider_.draw(fcToSlider(p.filterCutoff));
        qSlider_.draw(qToSlider(p.filterQ));
        envSlider_.draw((int)(p.filterEnvAmt * 127));
        detSlider_.draw((int)((p.detuneAmount + 1.0f) * 63.5f));
        sprSlider_.draw((int)(p.detuneSpread * 127));
        drawFilterMode(p.filterMode);
        drawFooter(false, presetIdx);
        drawValueLabels(p);
    }

    // Draw only the slider values that changed (called from loop if param edited)
    void updateSlider(int sliderIndex, float normalised)
    {
        // sliderIndex: 0-5=voice, 6=master, 7=atk, 8=fc, 9=q, 10=env, 11=det, 12=spr
        int val = (int)(normalised * 127);
        switch (sliderIndex) {
            case  0: case 1: case 2: case 3: case 4: case 5:
                voiceSlider_[sliderIndex]->draw(val); break;
            case  6: masterSlider_.draw(val); break;
            case  7: atkSlider_.draw(val);    break;
            case  8: fcSlider_.draw(val);     break;
            case  9: qSlider_.draw(val);      break;
            case 10: envSlider_.draw(val);    break;
            case 11: detSlider_.draw(val);    break;
            case 12: sprSlider_.draw(val);    break;
        }
        // Refresh label
        drawValueLabel(sliderIndex, normalised);
    }

    void drawFooter(bool bypass, int presetIdx)
    {
        // FS1 indicator
        tft_.fillRoundRect(2, FOOTER_Y, 75, 20, 3, bypass ? C_RED : C_DARKGREY);
        tft_.setTextColor(C_WHITE, bypass ? C_RED : C_DARKGREY);
        tft_.setTextSize(1);
        tft_.setCursor(6, FOOTER_Y + 6);
        tft_.print(bypass ? "BYPASS ON" : "BYPASS OFF");

        // Preset navigation (centre)
        tft_.fillRoundRect(100, FOOTER_Y, 120, 20, 3, C_DARKGREY);
        tft_.setTextColor(C_WHITE, C_DARKGREY);
        tft_.setTextSize(1);
        tft_.setCursor(108, FOOTER_Y + 6);
        char buf[24];
        snprintf(buf, sizeof(buf), "< PRESET %d / %d >", presetIdx + 1, NUM_PRESETS);
        tft_.print(buf);

        // FS2 indicator
        tft_.fillRoundRect(244, FOOTER_Y, 74, 20, 3, C_DARKGREY);
        tft_.setTextColor(C_WHITE, C_DARKGREY);
        tft_.setCursor(248, FOOTER_Y + 6);
        tft_.print("FS2: PRESET+");
    }

    void drawBypassIndicator(bool bypass)
    {
        tft_.fillRoundRect(2, FOOTER_Y, 75, 20, 3, bypass ? C_RED : C_DARKGREY);
        tft_.setTextColor(C_WHITE, bypass ? C_RED : C_DARKGREY);
        tft_.setTextSize(1);
        tft_.setCursor(6, FOOTER_Y + 6);
        tft_.print(bypass ? "BYPASS ON " : "BYPASS OFF");
    }

    // Touch handling – returns true if a slider changed
    // Caller must check which parameter changed via getChangedParam()
    bool processTouch(TeensyParams& p)
    {
        if (!touch_.touched()) return false;
        TS_Point pt = touch_.getPoint();
        int tx = map(pt.x, 362, 3865, 0, 320);
        int ty = map(pt.y, 251, 3884, 0, 240);

        bool changed = false;

        // Voice sliders
        for (int v = 0; v < NUM_VOICES; v++) {
            if (voiceSlider_[v]->slide(tx, ty)) {
                p.voiceLevel[v] = voiceSlider_[v]->value / 127.0f;
                drawValueLabel(v, p.voiceLevel[v]);
                changed = true;
            }
        }
        // Master
        if (masterSlider_.slide(tx, ty)) {
            p.masterVolume = masterSlider_.value / 127.0f;
            drawValueLabel(6, p.masterVolume);
            changed = true;
        }
        // ATK
        if (atkSlider_.slide(tx, ty)) {
            p.attackTime = sliderToAttack((int)atkSlider_.value);
            drawValueLabel(7, atkSlider_.value / 127.0f);
            changed = true;
        }
        // FC
        if (fcSlider_.slide(tx, ty)) {
            p.filterCutoff = sliderToFc((int)fcSlider_.value);
            drawValueLabel(8, fcSlider_.value / 127.0f);
            changed = true;
        }
        // Q
        if (qSlider_.slide(tx, ty)) {
            p.filterQ = sliderToQ((int)qSlider_.value);
            drawValueLabel(9, qSlider_.value / 127.0f);
            changed = true;
        }
        // ENV
        if (envSlider_.slide(tx, ty)) {
            p.filterEnvAmt = envSlider_.value / 127.0f;
            drawValueLabel(10, p.filterEnvAmt);
            changed = true;
        }
        // DET
        if (detSlider_.slide(tx, ty)) {
            p.detuneAmount = (detSlider_.value / 63.5f) - 1.0f;
            drawValueLabel(11, detSlider_.value / 127.0f);
            changed = true;
        }
        // SPR
        if (sprSlider_.slide(tx, ty)) {
            p.detuneSpread = sprSlider_.value / 127.0f;
            drawValueLabel(12, p.detuneSpread);
            changed = true;
        }
        return changed;
    }

    // Call when encoder 1 changes preset display header
    void drawTopBar(const char* presetName, int presetIdx)
    {
        tft_.fillRect(0, 0, 320, 19, C_BLACK);
        tft_.setTextColor(C_GREEN, C_BLACK);
        tft_.setTextSize(2);
        tft_.setCursor(2, 2);
        char buf[32];
        snprintf(buf, sizeof(buf), "%02d: %-14s", presetIdx + 1, presetName);
        tft_.print(buf);
    }

    // Highlight the currently-selected parameter (encoder 2 edits it)
    void highlightParam(int paramIdx, bool on)
    {
        // Draw a coloured border around the relevant slider column
        int x = paramToSliderX(paramIdx);
        if (x < 0) return;
        uint16_t col = on ? C_YELLOW : C_BLACK;
        tft_.drawRect(x - 2, VOICE_SLIDER_Y - 2, VOICE_SLIDER_W + 4,
                      VOICE_SLIDER_H + 4, col);
    }

private:
    ILI9341_t3&        tft_;
    XPT2046_Touchscreen& touch_;
    TeensyParams        params_{};

    // Voice sliders (0-5) + master (index 6 → masterSlider_)
    SliderV  voiceSliders_[NUM_VOICES];   // raw objects
    SliderV* voiceSlider_[NUM_VOICES];    // convenience pointers
    SliderV  masterSlider_;

    // Right panel sliders
    SliderV  atkSlider_;
    SliderV  fcSlider_;
    SliderV  qSlider_;
    SliderV  envSlider_;

    // Bottom strip sliders (horizontal)
    SliderH  detSlider_;
    SliderH  sprSlider_;

    // ---- Init/draw helpers ----

    void initSliders()
    {
        // Voice sliders  init(x, y, height, min, max, initialVal, snap, fillCol, trackCol, handleCol)
        for (int v = 0; v < NUM_VOICES; v++) {
            voiceSlider_[v] = &voiceSliders_[v];
            voiceSlider_[v]->init(VOICE_SLIDER_X[v], VOICE_SLIDER_Y,
                                  VOICE_SLIDER_H, 0, 127,
                                  (int)(params_.voiceLevel[v] * 127), 0,
                                  SL_FILL, SL_TRACK, SL_HANDLE);
        }
        // Master slider
        masterSlider_.init(VOICE_SLIDER_X[6], VOICE_SLIDER_Y,
                           VOICE_SLIDER_H, 0, 127, 100, 0,
                           C_ORANGE, SL_TRACK, SL_HANDLE);

        // Right panel
        atkSlider_.init(RPANEL_X[0], RPANEL_Y, RPANEL_H, 0, 127, 1, 0,
                        C_CYAN, SL_TRACK, SL_HANDLE);
        fcSlider_.init(RPANEL_X[1], RPANEL_Y, RPANEL_H, 0, 127, 127, 0,
                       C_CYAN, SL_TRACK, SL_HANDLE);
        qSlider_.init(RPANEL_X[2], RPANEL_Y, RPANEL_H, 0, 127, 45, 0,
                      C_CYAN, SL_TRACK, SL_HANDLE);
        envSlider_.init(RPANEL_X[3], RPANEL_Y, RPANEL_H, 0, 127, 0, 0,
                        C_CYAN, SL_TRACK, SL_HANDLE);

        // Bottom strip (horizontal)
        detSlider_.init(35,  STRIP_Y + 6, 80, 0, 127, 64, 0,
                        C_GREY, SL_TRACK, SL_HANDLE);
        sprSlider_.init(175, STRIP_Y + 6, 80, 0, 127, 64, 0,
                        C_GREY, SL_TRACK, SL_HANDLE);
    }

    void drawStaticLayout()
    {
        // Background panels
        // Voice panel
        tft_.drawRoundRect(1, 20, 218, 133, 3, C_GREY);
        tft_.fillRoundRect(2, 21, 216, 131, 3, C_DARKGREY);

        // Right panel
        tft_.drawRoundRect(221, 20, 98, 133, 3, C_GREY);
        tft_.fillRoundRect(222, 21, 96, 131, 3, C_DARKGREY);

        // Strip panel
        tft_.drawRoundRect(1, STRIP_Y - 1, 318, STRIP_H + 2, 3, C_GREY);
        tft_.fillRoundRect(2, STRIP_Y,     316, STRIP_H,     3, C_DARKGREY);

        // Footer panel
        tft_.fillRect(0, FOOTER_Y - 1, 320, 1, C_GREY);

        // Slider lanes – voice
        for (int v = 0; v < NUM_VOICES; v++) {
            uint16_t laneCol = (v == 6) ? 0x2940 : C_BLACK;  // slightly different for master
            tft_.fillRoundRect(VOICE_SLIDER_X[v], VOICE_SLIDER_Y,
                               VOICE_SLIDER_W, VOICE_SLIDER_H, 3, laneCol);
        }
        tft_.fillRoundRect(VOICE_SLIDER_X[6], VOICE_SLIDER_Y,
                           VOICE_SLIDER_W, VOICE_SLIDER_H, 3, 0x2940);

        // Slider lanes – right panel
        for (int i = 0; i < 4; i++)
            tft_.fillRoundRect(RPANEL_X[i], RPANEL_Y,
                               RPANEL_W, RPANEL_H, 3, C_BLACK);

        // Lane lanes – bottom strip
        tft_.fillRoundRect(35,  STRIP_Y + 11, 80, 11, 3, C_BLACK);
        tft_.fillRoundRect(175, STRIP_Y + 11, 80, 11, 3, C_BLACK);

        // Labels – voice
        tft_.setTextSize(1);
        tft_.setTextColor(C_WHITE, C_DARKGREY);
        const char* vLabels[VOICE_COUNT] = {"DRY", "-2", "-1", "+5", "+1", "+2", "MST"};
        for (int v = 0; v < VOICE_COUNT; v++) {
            tft_.setCursor(VOICE_SLIDER_X[v] - 1, VOICE_SLIDER_Y + VOICE_SLIDER_H + 4);
            tft_.print(vLabels[v]);
        }

        // Labels – right panel
        const char* rLabels[4] = {"ATK", "FC", "Q", "ENV"};
        for (int i = 0; i < 4; i++) {
            tft_.setCursor(RPANEL_X[i] - 1, RPANEL_Y + RPANEL_H + 4);
            tft_.print(rLabels[i]);
        }

        // Labels – strip
        tft_.setCursor(2, STRIP_Y + 4);    tft_.print("DETUNE");
        tft_.setCursor(120, STRIP_Y + 4);  tft_.print("SPREAD");
        tft_.setCursor(260, STRIP_Y + 4);  tft_.print("FMODE");
        tft_.setCursor(260, STRIP_Y + 14); tft_.print("ALGO");

        // Slider objects drawn via drawPreset()
    }

    void drawValueLabels(const TeensyParams& p)
    {
        // Print numeric value above each slider
        tft_.setTextSize(1);
        tft_.setTextColor(C_WHITE, C_DARKGREY);
        for (int v = 0; v < NUM_VOICES; v++) {
            tft_.fillRect(VOICE_SLIDER_X[v] - 1, VOICE_SLIDER_Y - 11, 18, 10, C_DARKGREY);
            tft_.setCursor(VOICE_SLIDER_X[v], VOICE_SLIDER_Y - 10);
            tft_.print((int)(p.voiceLevel[v] * 100));
        }
        tft_.fillRect(VOICE_SLIDER_X[6] - 1, VOICE_SLIDER_Y - 11, 18, 10, C_DARKGREY);
        tft_.setCursor(VOICE_SLIDER_X[6], VOICE_SLIDER_Y - 10);
        tft_.print((int)(p.masterVolume * 100));
    }

    void drawValueLabel(int idx, float norm)
    {
        int val = (int)(norm * 100);
        tft_.setTextSize(1);
        tft_.setTextColor(C_WHITE, C_DARKGREY);
        int lx = paramToSliderX(idx);
        if (lx < 0) return;
        tft_.fillRect(lx - 1, VOICE_SLIDER_Y - 11, 18, 10, C_DARKGREY);
        tft_.setCursor(lx, VOICE_SLIDER_Y - 10);
        tft_.print(val);
    }

    void drawFilterMode(FilterMode fm)
    {
        tft_.setTextSize(1);
        tft_.setTextColor(C_YELLOW, C_DARKGREY);
        tft_.fillRect(260, STRIP_Y + 14, 56, 10, C_DARKGREY);
        tft_.setCursor(260, STRIP_Y + 14);
        switch (fm) {
            case FilterMode::LowPass:  tft_.print("LP"); break;
            case FilterMode::HighPass: tft_.print("HP"); break;
            case FilterMode::BandPass: tft_.print("BP"); break;
        }
    }

    // ---- Scale conversions ----
    // Attack: slider 0-127 → 0.001s..2.0s (log)
    static int attackToSlider(float t)
    {
        t = constrain(t, 0.001f, 2.0f);
        return (int)(logf(t / 0.001f) / logf(2000.0f) * 127);
    }
    static float sliderToAttack(int v)
    {
        return 0.001f * powf(2000.0f, v / 127.0f);
    }

    // Filter cutoff: 20Hz..20kHz log
    static int fcToSlider(float fc)
    {
        fc = constrain(fc, 20.0f, 20000.0f);
        return (int)(logf(fc / 20.0f) / logf(1000.0f) * 127);
    }
    static float sliderToFc(int v)
    {
        return 20.0f * powf(1000.0f, v / 127.0f);
    }

    // Q: 0.5..8.0 log
    static int qToSlider(float q)
    {
        q = constrain(q, 0.5f, 8.0f);
        return (int)(logf(q / 0.5f) / logf(16.0f) * 127);
    }
    static float sliderToQ(int v)
    {
        return 0.5f * powf(16.0f, v / 127.0f);
    }

    // Map param index to slider X for highlight/label
    int paramToSliderX(int idx)
    {
        if (idx >= 0 && idx < NUM_VOICES) return VOICE_SLIDER_X[idx];
        if (idx == 6) return VOICE_SLIDER_X[6];
        if (idx == 7) return RPANEL_X[0];
        if (idx == 8) return RPANEL_X[1];
        if (idx == 9) return RPANEL_X[2];
        if (idx == 10) return RPANEL_X[3];
        return -1;
    }
};

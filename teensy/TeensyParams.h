#pragma once
#include <Arduino.h>

// ============================================================
//  Voice enumeration – mirrors PC src/Parameters.h
// ============================================================
enum Voice {
    VOICE_DRY  = 0,
    VOICE_SUB2 = 1,   // -2 oct  (×0.25)
    VOICE_SUB1 = 2,   // -1 oct  (×0.50)
    VOICE_FIFTH= 3,   // +5th    (×1.498)
    VOICE_OCT1 = 4,   // +1 oct  (×2.0)
    VOICE_OCT2 = 5,   // +2 oct  (×4.0)
    NUM_VOICES = 6
};

static constexpr float VOICE_RATIOS[NUM_VOICES] = {
    1.0f, 0.25f, 0.5f, 1.4983f, 2.0f, 4.0f
};

static constexpr const char* VOICE_NAMES[NUM_VOICES] = {
    "DRY", "-2", "-1", "+5th", "+1", "+2"
};

enum class FilterMode : uint8_t {
    LowPass  = 0,
    HighPass = 1,
    BandPass = 2
};

// ============================================================
//  Live parameters (in RAM, not stored – only voiceLevel etc
//  are stored in presets; runtime booleans stay separate)
// ============================================================
struct TeensyParams {
    float voiceLevel[NUM_VOICES] = {0.8f, 0.0f, 0.5f, 0.0f, 0.5f, 0.0f};
    float masterVolume = 0.8f;
    float attackTime   = 0.005f;   // swell rise time (seconds)
    float detuneAmount = 0.0f;
    float detuneSpread = 0.5f;
    float filterCutoff = 18000.0f;
    float filterQ      = 0.707f;
    float filterEnvAmt = 0.0f;
    FilterMode filterMode = FilterMode::LowPass;
};

// ============================================================
//  Preset (EEPROM-serialisable, ~64 bytes)
// ============================================================
struct Preset {
    char   name[16];               // null-terminated
    float  voiceLevel[NUM_VOICES]; // 24 bytes
    float  masterVolume;
    float  attackTime;
    float  filterCutoff;
    float  filterQ;
    float  filterEnvAmt;
    uint8_t filterMode;            // cast FilterMode
    float  detuneAmount;
    float  detuneSpread;
    uint8_t _pad[3];               // alignment to 64 bytes total
};
static_assert(sizeof(Preset) <= 64, "Preset struct exceeds 64 bytes");

// Default preset bank
inline void buildDefaultPresets(Preset presets[], int n)
{
    // Helper to fill a preset
    auto fill = [](Preset& p, const char* name,
                   float dry, float s2, float s1, float fifth, float o1, float o2,
                   float master, float atk,
                   float fc, float q, float env, FilterMode fm,
                   float det, float spr)
    {
        strncpy(p.name, name, 15); p.name[15] = '\0';
        p.voiceLevel[0]=dry; p.voiceLevel[1]=s2; p.voiceLevel[2]=s1;
        p.voiceLevel[3]=fifth; p.voiceLevel[4]=o1; p.voiceLevel[5]=o2;
        p.masterVolume=master; p.attackTime=atk;
        p.filterCutoff=fc; p.filterQ=q; p.filterEnvAmt=env;
        p.filterMode=(uint8_t)fm;
        p.detuneAmount=det; p.detuneSpread=spr;
    };

    //                name         DRY   -2     -1    +5th  +1    +2   MSTR  ATK     FC     Q    ENV  MODE               DET  SPR
    fill(presets[0], "Cathedral",  0.8f, 0.0f,  0.5f, 0.0f, 0.5f, 0.0f, 0.8f, 0.08f, 3000,0.707f,0.4f,FilterMode::LowPass,  0.0f,0.5f);
    fill(presets[1], "POG Bass",   0.7f, 0.8f,  0.6f, 0.0f, 0.0f, 0.0f, 0.8f, 0.005f,18000,0.707f,0.0f,FilterMode::LowPass,  0.0f,0.5f);
    fill(presets[2], "Octave Up",  0.6f, 0.0f,  0.0f, 0.0f, 0.8f, 0.4f, 0.8f, 0.005f,18000,0.707f,0.0f,FilterMode::LowPass,  0.0f,0.5f);
    fill(presets[3], "Fifth Harm", 0.7f, 0.0f,  0.0f, 0.7f, 0.0f, 0.0f, 0.8f, 0.01f, 18000,0.707f,0.0f,FilterMode::LowPass,  0.0f,0.5f);
    fill(presets[4], "Sub Drone",  0.5f, 0.7f,  0.7f, 0.0f, 0.0f, 0.0f, 0.8f, 0.10f, 800, 1.5f,  0.6f,FilterMode::LowPass,  0.02f,0.5f);
    fill(presets[5], "Full Stack", 0.6f, 0.4f,  0.5f, 0.3f, 0.5f, 0.3f, 0.7f, 0.02f, 8000,0.707f,0.3f,FilterMode::LowPass,  0.0f,0.5f);
    fill(presets[6], "Swell Pads", 0.4f, 0.0f,  0.5f, 0.5f, 0.5f, 0.0f, 0.8f, 0.15f, 5000,1.0f,  0.5f,FilterMode::LowPass,  0.01f,0.5f);
    fill(presets[7], "User",       0.8f, 0.0f,  0.0f, 0.0f, 0.0f, 0.0f, 0.8f, 0.005f,18000,0.707f,0.0f,FilterMode::LowPass,  0.0f,0.5f);
}

#pragma once
#include <EEPROM.h>
#include "Pins.h"
#include "TeensyParams.h"

// ============================================================
//  PresetManager – save/load 8 presets to Teensy EEPROM
//  Layout: [magic(1)] [presetIndex(1)] [Preset×8 (64 bytes each)]
//  Total: 2 + 8×64 = 514 bytes  (Teensy 4.1 has 4 284 bytes)
// ============================================================
class PresetManager {
public:
    static constexpr int HEADER_SIZE = 2;           // magic + last-used index

    void begin()
    {
        if (EEPROM.read(EEPROM_BASE_ADDR) != EEPROM_MAGIC) {
            // First boot – write defaults
            buildDefaultPresets(presets_, NUM_PRESETS);
            saveAll();
        } else {
            loadAll();
        }
        currentIndex_ = EEPROM.read(EEPROM_BASE_ADDR + 1);
        if (currentIndex_ >= NUM_PRESETS) currentIndex_ = 0;
    }

    const Preset& current() const { return presets_[currentIndex_]; }
    Preset& current()              { return presets_[currentIndex_]; }
    int     currentIndex() const   { return currentIndex_; }

    void select(int idx)
    {
        if (idx < 0) idx = NUM_PRESETS - 1;
        if (idx >= NUM_PRESETS) idx = 0;
        currentIndex_ = idx;
        EEPROM.update(EEPROM_BASE_ADDR + 1, (uint8_t)currentIndex_);
    }

    void next() { select(currentIndex_ + 1); }
    void prev() { select(currentIndex_ - 1); }

    // Apply current preset to params
    void applyTo(TeensyParams& p) const
    {
        const Preset& pr = presets_[currentIndex_];
        for (int i = 0; i < NUM_VOICES; i++) p.voiceLevel[i] = pr.voiceLevel[i];
        p.masterVolume = pr.masterVolume;
        p.attackTime   = pr.attackTime;
        p.filterCutoff = pr.filterCutoff;
        p.filterQ      = pr.filterQ;
        p.filterEnvAmt = pr.filterEnvAmt;
        p.filterMode   = (FilterMode)pr.filterMode;
        p.detuneAmount = pr.detuneAmount;
        p.detuneSpread = pr.detuneSpread;
    }

    // Copy params into current preset, then save
    void saveFrom(const TeensyParams& p, const char* name = nullptr)
    {
        Preset& pr = presets_[currentIndex_];
        if (name) { strncpy(pr.name, name, 15); pr.name[15] = '\0'; }
        for (int i = 0; i < NUM_VOICES; i++) pr.voiceLevel[i] = p.voiceLevel[i];
        pr.masterVolume = p.masterVolume;
        pr.attackTime   = p.attackTime;
        pr.filterCutoff = p.filterCutoff;
        pr.filterQ      = p.filterQ;
        pr.filterEnvAmt = p.filterEnvAmt;
        pr.filterMode   = (uint8_t)p.filterMode;
        pr.detuneAmount = p.detuneAmount;
        pr.detuneSpread = p.detuneSpread;
        savePreset(currentIndex_);
    }

    const char* name(int idx) const { return presets_[idx].name; }

private:
    Preset presets_[NUM_PRESETS];
    int    currentIndex_ = 0;

    void saveAll()
    {
        EEPROM.update(EEPROM_BASE_ADDR, EEPROM_MAGIC);
        EEPROM.update(EEPROM_BASE_ADDR + 1, (uint8_t)currentIndex_);
        for (int i = 0; i < NUM_PRESETS; i++) savePreset(i);
    }

    void loadAll()
    {
        for (int i = 0; i < NUM_PRESETS; i++) {
            int addr = EEPROM_BASE_ADDR + HEADER_SIZE + i * (int)sizeof(Preset);
            EEPROM.get(addr, presets_[i]);
        }
    }

    void savePreset(int idx)
    {
        int addr = EEPROM_BASE_ADDR + HEADER_SIZE + idx * (int)sizeof(Preset);
        EEPROM.put(addr, presets_[idx]);
    }
};

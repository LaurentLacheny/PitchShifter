#pragma once

// ============================================================
//  Polyphonic Octaver – Teensy 4.1 pin definitions
//  Hardware: Teensy 4.1 + Audio Shield (SGTL5000)
// ============================================================

// ---- ILI9341 TFT (SPI0) ----
#define TFT_CS      9
#define TFT_DC     10
// MOSI=11, MISO=12, SCK=13  (hardware SPI – shared with Audio Shield)

// ---- XPT2046 Touch (same SPI bus) ----
#define TOUCH_CS    4
#define TOUCH_IRQ   3

// ---- Rotary Encoder 1 (Preset / navigate) ----
#define ENC1_A     24
#define ENC1_B     25
#define ENC1_BTN   28   // push-button (Bounce2)

// ---- Rotary Encoder 2 (Parameter edit) ----
#define ENC2_A     26
#define ENC2_B     27
#define ENC2_BTN   29   // push-button (Bounce2)

// ---- Foot Switches ----
#define FS1_PIN    30   // Effect bypass (toggle)
#define FS2_PIN    31   // Preset step +1

// ---- Audio Shield (SGTL5000) – standard Teensy Audio Board pins ----
// I2S: 7(MCLK), 8(BCLK), 20(FS), 6(RX), 22(TX)  – handled by Audio Library
// I2C: 18(SDA), 19(SCL)

// ---- EEPROM preset storage ----
// Teensy 4.1 has 4 KB EEPROM – 8 presets × ~64 bytes = 512 bytes used
#define EEPROM_MAGIC      0xA5          // sanity marker
#define EEPROM_BASE_ADDR  0             // first byte
#define NUM_PRESETS        8

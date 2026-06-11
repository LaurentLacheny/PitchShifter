#include "WavReader.h"

#include <fstream>
#include <cstring>
#include <algorithm>

// ---- Little-endian helpers ----
static uint16_t readU16LE(std::ifstream& f)
{
    uint8_t b[2];
    f.read(reinterpret_cast<char*>(b), 2);
    return static_cast<uint16_t>(b[0] | (b[1] << 8));
}

static uint32_t readU32LE(std::ifstream& f)
{
    uint8_t b[4];
    f.read(reinterpret_cast<char*>(b), 4);
    return static_cast<uint32_t>(b[0] | (b[1] << 8) | (b[2] << 16) | (b[3] << 24));
}

// ---- WavReader::load ----
bool WavReader::load(const std::string& filename)
{
    std::ifstream f(filename, std::ios::binary);
    if (!f.is_open()) return false;

    // RIFF header
    char tag[4];
    f.read(tag, 4);
    if (std::strncmp(tag, "RIFF", 4) != 0) return false;
    readU32LE(f);   // file size – ignored
    f.read(tag, 4);
    if (std::strncmp(tag, "WAVE", 4) != 0) return false;

    uint16_t audioFormat   = 1;
    uint16_t numChannels   = 1;
    uint32_t sampleRate    = 44100;
    uint16_t bitsPerSample = 16;
    bool     fmtFound      = false;
    bool     dataFound     = false;

    while (f.good() && !dataFound) {
        f.read(tag, 4);
        if (f.gcount() < 4) break;
        const uint32_t chunkSize = readU32LE(f);

        if (std::strncmp(tag, "fmt ", 4) == 0) {
            audioFormat  = readU16LE(f);
            numChannels  = readU16LE(f);
            sampleRate   = readU32LE(f);
            readU32LE(f);           // byteRate  – ignored
            readU16LE(f);           // blockAlign – ignored
            bitsPerSample = readU16LE(f);
            // Skip any extra fmt bytes (e.g. extensible format)
            if (chunkSize > 16)
                f.seekg(static_cast<std::streamoff>(chunkSize) - 16, std::ios::cur);
            fmtFound = true;

        } else if (std::strncmp(tag, "data", 4) == 0 && fmtFound) {
            sampleRate_  = static_cast<int>(sampleRate);
            numChannels_ = static_cast<int>(numChannels);
            readPos_     = 0;

            const size_t bytesPerSample = bitsPerSample / 8;
            const size_t numSamples     = chunkSize / bytesPerSample;
            samples_.resize(numSamples);

            if (audioFormat == 3 && bitsPerSample == 32) {
                // IEEE float 32
                f.read(reinterpret_cast<char*>(samples_.data()),
                       static_cast<std::streamsize>(chunkSize));

            } else if (audioFormat == 1 && bitsPerSample == 16) {
                std::vector<int16_t> raw(numSamples);
                f.read(reinterpret_cast<char*>(raw.data()),
                       static_cast<std::streamsize>(chunkSize));
                for (size_t i = 0; i < numSamples; ++i)
                    samples_[i] = raw[i] / 32768.0f;

            } else if (audioFormat == 1 && bitsPerSample == 24) {
                for (size_t i = 0; i < numSamples; ++i) {
                    uint8_t b[3];
                    f.read(reinterpret_cast<char*>(b), 3);
                    int32_t val = (static_cast<int32_t>(b[2]) << 16)
                                | (static_cast<int32_t>(b[1]) << 8)
                                |  static_cast<int32_t>(b[0]);
                    if (val & 0x800000) val |= 0xFF000000; // sign extend
                    samples_[i] = static_cast<float>(val) / 8388608.0f;
                }

            } else if (audioFormat == 1 && bitsPerSample == 32) {
                std::vector<int32_t> raw(numSamples);
                f.read(reinterpret_cast<char*>(raw.data()),
                       static_cast<std::streamsize>(chunkSize));
                for (size_t i = 0; i < numSamples; ++i)
                    samples_[i] = static_cast<float>(raw[i]) / 2147483648.0f;

            } else {
                return false; // unsupported sub-format
            }
            dataFound = true;

        } else {
            // Skip unknown chunk
            f.seekg(static_cast<std::streamoff>(chunkSize), std::ios::cur);
        }
    }
    return dataFound;
}

// ---- WavReader::readFrames ----
void WavReader::readFrames(float* buffer, int count)
{
    const size_t numFrames = numChannels_ > 0
        ? samples_.size() / static_cast<size_t>(numChannels_) : 0;

    if (numFrames == 0) {
        std::fill(buffer, buffer + count, 0.0f);
        return;
    }

    const float invCh = 1.0f / static_cast<float>(numChannels_);

    for (int i = 0; i < count; ++i) {
        if (readPos_ >= numFrames) readPos_ = 0; // loop

        float mono = 0.0f;
        for (int ch = 0; ch < numChannels_; ++ch)
            mono += samples_[readPos_ * static_cast<size_t>(numChannels_) + ch];

        buffer[i] = mono * invCh;
        ++readPos_;
    }
}

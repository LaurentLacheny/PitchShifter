#pragma once

#include <string>
#include <vector>
#include <cstdint>

// Minimal RIFF/WAV reader.
// Supports PCM-16, PCM-24, PCM-32 and IEEE-float-32.
// Always outputs mono float samples (multi-channel files are mixed down).
class WavReader {
public:
    // Load the WAV file into memory. Returns false on failure.
    bool load(const std::string& filename);

    int    getSampleRate()  const { return sampleRate_; }
    int    getNumChannels() const { return numChannels_; }
    size_t getNumFrames()   const { return numChannels_ ? samples_.size() / numChannels_ : 0; }
    bool   isLoaded()       const { return !samples_.empty(); }

    // Read the next `count` mono frames (looping at EOF).
    // Multichannel files are mixed down to mono.
    void readFrames(float* buffer, int count);

    void reset() { readPos_ = 0; }

private:
    int    sampleRate_  = 44100;
    int    numChannels_ = 1;
    size_t readPos_     = 0;
    std::vector<float> samples_;   // interleaved, all channels
};

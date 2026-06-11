#pragma once

#include <portaudio.h>
#include <atomic>
#include <mutex>
#include <vector>

#include "Parameters.h"
#include "WavReader.h"
#include "VoiceProcessor.h"

// -----------------------------------------------------------------------
//  AudioEngine
//  Wraps PortAudio for real-time audio output.
//  Reads from a WAV file (via WavReader) and processes through
//  VoiceProcessor on every callback.
// -----------------------------------------------------------------------
class AudioEngine {
public:
    AudioEngine()  = default;
    ~AudioEngine();

    // Load WAV + open PortAudio stream.  Call before start().
    bool init(const Parameters& params);

    // Thread-safe: may be called from the main thread while running.
    void setParameters(const Parameters& params);

    bool start();
    void stop();
    bool isRunning() const { return running_.load(); }

    // Debug statistics (updated each callback)
    float getCpuLoadPct() const { return cpuLoad_.load();   }
    float getLatencyMs()  const { return latencyMs_.load(); }

private:
    static int paCallback(const void* in, void* out,
                          unsigned long frames,
                          const PaStreamCallbackTimeInfo* timeInfo,
                          PaStreamCallbackFlags flags,
                          void* userData);

    int processCallback(float* out, unsigned long frames);

    PaStream*      stream_      = nullptr;
    float          sampleRate_  = 48000.0f;
    float          bufDurationMs_ = 0.0f;  // cached: hopSize / sampleRate * 1000

    WavReader      wavReader_;
    VoiceProcessor voiceProc_;

    // Double-buffer for parameter updates (main→audio thread)
    std::mutex  paramsMtx_;
    Parameters  paramsAudio_;   // used by audio callback
    Parameters  paramsMain_;    // written by setParameters()
    bool        paramsUpdated_ = false;

    std::vector<float> inBuf_;
    std::vector<float> outBuf_;

    std::atomic<bool>  running_  { false };
    std::atomic<float> cpuLoad_  { 0.0f  };
    std::atomic<float> latencyMs_{ 0.0f  };
};

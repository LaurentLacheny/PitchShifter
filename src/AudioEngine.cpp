#include "AudioEngine.h"

#include <iostream>
#include <cstring>
#include <chrono>

// ---------------------------------------------------------------------------
//  Destructor
// ---------------------------------------------------------------------------
AudioEngine::~AudioEngine()
{
    stop();
    if (stream_) {
        Pa_CloseStream(stream_);
        stream_ = nullptr;
    }
    Pa_Terminate();
}

// ---------------------------------------------------------------------------
//  init
// ---------------------------------------------------------------------------
bool AudioEngine::init(const Parameters& params)
{
    paramsMain_  = params;
    paramsAudio_ = params;

    // ---- PortAudio ----
    PaError err = Pa_Initialize();
    if (err != paNoError) {
        std::cerr << "[AudioEngine] Pa_Initialize: " << Pa_GetErrorText(err) << "\n";
        return false;
    }

    // ---- Load WAV ----
    if (params.inputFile.empty()) {
        std::cerr << "[AudioEngine] No input file specified.\n";
        return false;
    }
    if (!wavReader_.load(params.inputFile)) {
        std::cerr << "[AudioEngine] Cannot load: " << params.inputFile << "\n";
        return false;
    }
    std::cout << "[AudioEngine] Loaded: " << params.inputFile
              << "  (" << wavReader_.getSampleRate() << " Hz, "
              << wavReader_.getNumChannels() << " ch, "
              << wavReader_.getNumFrames()   << " frames)\n";

    sampleRate_ = static_cast<float>(wavReader_.getSampleRate());

    // ---- Init VoiceProcessor ----
    Parameters vp = params;
    vp.sampleRate = sampleRate_;
    paramsAudio_  = vp;

    voiceProc_.init(paramsAudio_);

    const int hopSize = params.hopSize;
    inBuf_.resize (static_cast<size_t>(hopSize), 0.0f);
    outBuf_.resize(static_cast<size_t>(hopSize), 0.0f);
    bufDurationMs_ = static_cast<float>(hopSize) / sampleRate_ * 1000.0f;

    // ---- Open PortAudio output stream ----
    PaStreamParameters outP;
    outP.device                    = Pa_GetDefaultOutputDevice();
    if (outP.device == paNoDevice) {
        std::cerr << "[AudioEngine] No default output device.\n";
        return false;
    }
    outP.channelCount              = 1;   // mono
    outP.sampleFormat              = paFloat32;
    outP.suggestedLatency          =
        Pa_GetDeviceInfo(outP.device)->defaultLowOutputLatency;
    outP.hostApiSpecificStreamInfo = nullptr;

    err = Pa_OpenStream(
        &stream_,
        nullptr,          // no input
        &outP,
        static_cast<double>(wavReader_.getSampleRate()),
        static_cast<unsigned long>(hopSize),
        paClipOff,
        &AudioEngine::paCallback,
        this);

    if (err != paNoError) {
        std::cerr << "[AudioEngine] Pa_OpenStream: " << Pa_GetErrorText(err) << "\n";
        return false;
    }

    // ---- Compute and cache total latency ----
    const PaStreamInfo* info = Pa_GetStreamInfo(stream_);
    const float algoMs  = static_cast<float>(params.fftSize - params.hopSize)
                        / sampleRate_ * 1000.0f;
    const float paMs    = info ? static_cast<float>(info->outputLatency) * 1000.0f : 0.0f;
    latencyMs_.store(algoMs + paMs);

    std::cout << "[AudioEngine] Algo latency: " << algoMs
              << " ms  |  PA latency: " << paMs
              << " ms  |  Total: " << (algoMs + paMs) << " ms\n";
    return true;
}

// ---------------------------------------------------------------------------
//  setParameters  (main thread)
// ---------------------------------------------------------------------------
void AudioEngine::setParameters(const Parameters& params)
{
    std::lock_guard<std::mutex> lk(paramsMtx_);
    paramsMain_    = params;
    paramsUpdated_ = true;
}

// ---------------------------------------------------------------------------
//  start / stop
// ---------------------------------------------------------------------------
bool AudioEngine::start()
{
    if (!stream_) return false;
    PaError err = Pa_StartStream(stream_);
    if (err != paNoError) {
        std::cerr << "[AudioEngine] Pa_StartStream: " << Pa_GetErrorText(err) << "\n";
        return false;
    }
    running_.store(true);
    return true;
}

void AudioEngine::stop()
{
    if (stream_ && running_.load()) {
        Pa_StopStream(stream_);
        running_.store(false);
    }
}

// ---------------------------------------------------------------------------
//  PortAudio callback (static trampoline)
// ---------------------------------------------------------------------------
int AudioEngine::paCallback(const void* /*in*/, void* out,
                            unsigned long frames,
                            const PaStreamCallbackTimeInfo* timeInfo,
                            PaStreamCallbackFlags /*flags*/,
                            void* userData)
{
    return static_cast<AudioEngine*>(userData)
        ->processCallback(static_cast<float*>(out), frames);
}

// ---------------------------------------------------------------------------
//  processCallback  (audio thread)
// ---------------------------------------------------------------------------
int AudioEngine::processCallback(float* out, unsigned long frames)
{
    const auto t0 = std::chrono::high_resolution_clock::now();

    // Pick up parameter update from main thread if available
    {
        // try_lock: never block the audio thread
        if (paramsMtx_.try_lock()) {
            if (paramsUpdated_) {
                paramsAudio_   = paramsMain_;
                paramsUpdated_ = false;
                voiceProc_.setParameters(paramsAudio_);
            }
            paramsMtx_.unlock();
        }
    }

    const int n = static_cast<int>(frames);

    // Read input from WAV file
    wavReader_.readFrames(inBuf_.data(), n);

    // Process through voice engine
    voiceProc_.process(inBuf_.data(), outBuf_.data());

    // Copy to PortAudio output buffer
    std::memcpy(out, outBuf_.data(), static_cast<size_t>(n) * sizeof(float));

    // Update CPU-load estimate
    const auto t1       = std::chrono::high_resolution_clock::now();
    const float procMs  = std::chrono::duration<float, std::milli>(t1 - t0).count();
    cpuLoad_.store(procMs / bufDurationMs_ * 100.0f);

    return paContinue;
}

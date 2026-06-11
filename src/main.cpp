#include <iostream>
#include <iomanip>
#include <string>
#include <thread>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <algorithm>

#ifdef _WIN32
#  include <conio.h>
#else
#  include <termios.h>
#  include <unistd.h>
static int _kbhit() {
    struct timeval tv = {0, 0};
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(STDIN_FILENO, &fds);
    return select(1, &fds, nullptr, nullptr, &tv);
}
static int _getch() { return getchar(); }
#endif

#include "Parameters.h"
#include "AudioEngine.h"

// ---------------------------------------------------------------------------
//  printUsage
// ---------------------------------------------------------------------------
static void printUsage(const char* prog)
{
    std::cout <<
        "Usage: " << prog << " --input <file.wav> [options]\n"
        "\n"
        "Voice levels  [0.0 .. 1.0]:\n"
        "  --dry    <v>   Dry level              (default 0.8)\n"
        "  --sub2   <v>   -2 octaves level       (default 0.0)\n"
        "  --sub1   <v>   -1 octave level        (default 0.5)\n"
        "  --fifth  <v>   +5th level             (default 0.0)\n"
        "  --oct1   <v>   +1 octave level        (default 0.5)\n"
        "  --oct2   <v>   +2 octaves level       (default 0.0)\n"
        "  --master <v>   Master volume          (default 0.8)\n"
        "\n"
        "Effects:\n"
        "  --attack  <s>  Swell attack time (s)  (default 0.005 ≈ no swell)\n"
        "  --detune  <n>  Detune amount (semitones, default 0.0)\n"
        "\n"
        "Filter:\n"
        "  --fc    <Hz>   Filter cutoff Hz        (default 18000)\n"
        "  --fq    <v>    Filter Q                (default 0.707)\n"
        "  --fmode <m>    Filter mode: lp|hp|bp   (default lp)\n"
        "  --fenv  <v>    Envelope→cutoff amount  (default 0.0)\n"
        "\n"
        "Phase vocoder:\n"
        "  --fft   <N>    FFT size (power of 2)   (default 1024)\n"
        "  --hop   <N>    Hop size                (default 256)\n"
        "\n"
        "Algorithm:\n"
        "  --algo  <a>    pv  = Phase Vocoder (default)\n"
        "                 erb = ERB-PS2 band-shift (near-zero latency)\n"
        "\n"
        "Misc:\n"
        "  --debug        Enable debug output\n"
        "  --help         Show this help\n"
        "\n"
        "Interactive (while running):\n"
        "  q / Q          Quit\n"
        "  d / D          Toggle debug display\n";
}

// ---------------------------------------------------------------------------
//  parseFloat / parseInt helpers with bounds check
// ---------------------------------------------------------------------------
static float parseFloat(const char* s, float lo, float hi)
{
    float v = std::stof(s);
    return std::clamp(v, lo, hi);
}
static int parseInt(const char* s, int lo, int hi)
{
    int v = std::stoi(s);
    return std::clamp(v, lo, hi);
}

// ---------------------------------------------------------------------------
//  printDebug
// ---------------------------------------------------------------------------
static void printDebug(const AudioEngine& eng, const Parameters& p)
{
    std::cout << std::fixed << std::setprecision(1)
              << "\r[DBG] CPU: " << std::setw(5) << eng.getCpuLoadPct() << "%"
              << "  Latency: " << std::setw(6) << eng.getLatencyMs() << " ms"
              << "  |";
    for (int v = 0; v < NUM_VOICE_COUNT; ++v)
        std::cout << "  " << VOICE_NAMES[v] << ": "
                  << std::setprecision(2) << p.voiceLevel[v];
    std::cout << "  Master: " << std::setprecision(2) << p.masterVolume
              << "          " << std::flush;
}

// ---------------------------------------------------------------------------
//  main
// ---------------------------------------------------------------------------
int main(int argc, char* argv[])
{
    Parameters params;

    // ---- Parse CLI ----
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        auto next     = [&]() -> const char* {
            if (i + 1 < argc) return argv[++i];
            std::cerr << "Missing value for " << a << "\n";
            std::exit(1);
        };

        if      (std::strcmp(a, "--help")   == 0) { printUsage(argv[0]); return 0; }
        else if (std::strcmp(a, "--input")  == 0) params.inputFile              = next();
        else if (std::strcmp(a, "--dry")    == 0) params.voiceLevel[VOICE_DRY]  = parseFloat(next(), 0.f, 1.f);
        else if (std::strcmp(a, "--sub2")   == 0) params.voiceLevel[VOICE_SUB2] = parseFloat(next(), 0.f, 1.f);
        else if (std::strcmp(a, "--sub1")   == 0) params.voiceLevel[VOICE_SUB1] = parseFloat(next(), 0.f, 1.f);
        else if (std::strcmp(a, "--fifth")  == 0) params.voiceLevel[VOICE_FIFTH]= parseFloat(next(), 0.f, 1.f);
        else if (std::strcmp(a, "--oct1")   == 0) params.voiceLevel[VOICE_OCT1] = parseFloat(next(), 0.f, 1.f);
        else if (std::strcmp(a, "--oct2")   == 0) params.voiceLevel[VOICE_OCT2] = parseFloat(next(), 0.f, 1.f);
        else if (std::strcmp(a, "--master") == 0) params.masterVolume           = parseFloat(next(), 0.f, 1.f);
        else if (std::strcmp(a, "--attack") == 0) params.attackTime             = parseFloat(next(), 0.f, 4.f);
        else if (std::strcmp(a, "--detune") == 0) params.detuneAmount           = parseFloat(next(), 0.f, 1.f);
        else if (std::strcmp(a, "--fc")     == 0) params.filterCutoff           = parseFloat(next(), 20.f, 20000.f);
        else if (std::strcmp(a, "--fq")     == 0) params.filterQ                = parseFloat(next(), 0.1f, 20.f);
        else if (std::strcmp(a, "--fenv")   == 0) params.filterEnvAmt           = parseFloat(next(), 0.f, 1.f);
        else if (std::strcmp(a, "--fmode")  == 0) {
            const char* m = next();
            if      (std::strcmp(m, "hp") == 0) params.filterMode = FilterMode::HighPass;
            else if (std::strcmp(m, "bp") == 0) params.filterMode = FilterMode::BandPass;
            else                                params.filterMode = FilterMode::LowPass;
        }
        else if (std::strcmp(a, "--fft")   == 0) params.fftSize   = parseInt(next(), 64, 8192);
        else if (std::strcmp(a, "--hop")   == 0) params.hopSize    = parseInt(next(), 16, 2048);
        else if (std::strcmp(a, "--algo")  == 0) {
            const char* algo = next();
            if (std::strcmp(algo, "erb") == 0) params.algorithm = AlgorithmType::ERB;
            else                               params.algorithm = AlgorithmType::PhaseVocoder;
        }
        else if (std::strcmp(a, "--debug") == 0) params.debugMode  = true;
        else {
            std::cerr << "Unknown option: " << a << "\n";
            printUsage(argv[0]);
            return 1;
        }
    }

    if (params.inputFile.empty()) {
        std::cerr << "Error: --input <file.wav> is required.\n\n";
        printUsage(argv[0]);
        return 1;
    }

    // Sanity: hopSize must be ≤ fftSize
    if (params.hopSize > params.fftSize) {
        std::cerr << "Warning: hop-size > fft-size, clamping hop to fft/4.\n";
        params.hopSize = params.fftSize / 4;
    }

    // ---- Banner ----
    std::cout << "=== Polyphonic Octaver (POG3-style) ===\n"
              << "Input  : " << params.inputFile << "\n"
              << "Algo   : " << (params.algorithm == AlgorithmType::ERB ? "ERB-PS2 (near-zero latency)" : "Phase Vocoder") << "\n"
              << "FFT    : " << params.fftSize
              << "  Hop  : " << params.hopSize   << "\n"
              << "Voices :";
    for (int v = 0; v < NUM_VOICE_COUNT; ++v)
        if (params.voiceLevel[v] > 0.001f)
            std::cout << "  " << VOICE_NAMES[v] << "=" << params.voiceLevel[v];
    std::cout << "\n";

    // ---- Init & start audio ----
    AudioEngine engine;
    if (!engine.init(params)) {
        std::cerr << "Failed to initialise audio engine.\n";
        return 1;
    }
    if (!engine.start()) {
        std::cerr << "Failed to start audio stream.\n";
        return 1;
    }

    std::cout << "Playing...  Press 'q' to quit, 'd' to toggle debug.\n";

    // ---- Main loop ----
    while (engine.isRunning()) {
        if (params.debugMode)
            printDebug(engine, params);

#ifdef _WIN32
        if (_kbhit()) {
            const int ch = _getch();
            if (ch == 'q' || ch == 'Q') {
                std::cout << "\n";
                break;
            }
            if (ch == 'd' || ch == 'D') {
                params.debugMode = !params.debugMode;
                if (!params.debugMode) std::cout << "\n";
            }
        }
#else
        // On non-Windows, simple stdin check
        if (_kbhit()) {
            const int ch = _getch();
            if (ch == 'q' || ch == 'Q') { std::cout << "\n"; break; }
            if (ch == 'd' || ch == 'D') {
                params.debugMode = !params.debugMode;
                if (!params.debugMode) std::cout << "\n";
            }
        }
#endif
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    engine.stop();
    std::cout << "Done.\n";
    return 0;
}

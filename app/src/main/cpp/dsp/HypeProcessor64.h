#ifndef TSROSSA_HYPE_PROCESSOR_64_H
#define TSROSSA_HYPE_PROCESSOR_64_H

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "DspTypes.h"

class HypeProcessor64 {
public:
    static constexpr int kNumBands = 3;
    static constexpr double kPi = 3.14159265358979323846;

    struct SvfState { double s1 = 0.0; double s2 = 0.0; };

    HypeProcessor64();

    void prepare(double sampleRate, int maxBlockFrames);

    // Process in-place planar stereo buffers (length numFrames each).
    void processBlock(double *left, double *right, int numFrames);

    // Parameter targets (audio thread reads, UI thread writes via atomics)
    std::atomic<bool> enabled{false};

    std::atomic<double> hypeMix{0.5};
    std::atomic<double> targetDb{-24.0};
    std::atomic<double> tone{0.0};
    std::atomic<bool> autoGainEnabled{true};
    std::atomic<int> finalClipperMode{1}; // 0=Off,1=WetOnly,2=PostMix

    std::atomic<double> fc1{200.0};
    std::atomic<double> fc2{2000.0};

    // Per band (0=Low,1=Mid,2=High)
    std::atomic<int> compMode[kNumBands];      // 0 gentle..4 opto
    std::atomic<double> body[kNumBands];
    std::atomic<double> transient[kNumBands];
    std::atomic<double> maxGain[kNumBands];
    std::atomic<double> gateThreshold[kNumBands];
    std::atomic<bool> parallelGate[kNumBands];

    std::atomic<int> harmMode[kNumBands];      // 0 satur8,1 sine,2 even
    std::atomic<double> drive[kNumBands];
    std::atomic<double> intensity[kNumBands];
    std::atomic<double> widthDry[kNumBands];
    std::atomic<double> widthWet[kNumBands];

    // Telemetry
    std::atomic<double> gainReductionDb[kNumBands];
    std::atomic<double> thdPercent[kNumBands];
    std::atomic<double> autoGainDb{0.0};

    double getSampleRate() const { return sampleRate_; }

    // Debug helper for unit tests: one sample crossover, returns sum of bands and dry-aligned.
    void debugCrossover(double x, double fc1v, double fc2v, double &sumOut, double &dryOut);

private:
    // Smoothers
    struct Smoother {
        double cur = 0.0;
        double tgt = 0.0;
        double coeff = 1.0;
        void setCoeff(double tau, double fs) {
            if (tau <= 0.0 || fs <= 0.0) { coeff = 1.0; return; }
            coeff = 1.0 - std::exp(-1.0 / (tau * fs));
        }
        void setTarget(double t) { tgt = t; }
        inline double tick() { cur += coeff * (tgt - cur); return cur; }
    };

    double sampleRate_ = 48000.0;
    int maxFrames_ = 0;

    // Crossover states per channel
    SvfState xov_[2][11];

    // Smoothers
    Smoother sFc1_, sFc2_, sMix_, sTarget_, sTone_;
    Smoother sBody_[kNumBands], sTrans_[kNumBands], sMaxGain_[kNumBands];
    Smoother sDrive_[kNumBands], sIntensity_[kNumBands];
    Smoother sWidthDry_[kNumBands], sWidthWet_[kNumBands];
    Smoother sGateThr_[kNumBands];

    // Per-band compressor state
    double compEnv_[kNumBands] = {0,0,0};
    double gateW_[kNumBands] = {1,1,1};

    // Per-band saturator state per channel
    // prev input for delay z^-1 (dry alignment + ADAA)
    double satPrevIn_[2][kNumBands] = {{0,0,0},{0,0,0}};
    // u history
    double satU1_[2][kNumBands] = {{0,0,0},{0,0,0}};
    double satU2_[2][kNumBands] = {{0,0,0},{0,0,0}};
    // env power
    double satEnv2_[kNumBands] = {0,0,0};
    double ehPrev_[kNumBands] = {0,0,0};
    double muPrev_[kNumBands] = {0,0,0};
    // DC blocker state for even mode per channel
    double dcWprev_[2][kNumBands] = {{0,0,0},{0,0,0}};
    double dcYprev_[2][kNumBands] = {{0,0,0},{0,0,0}};
    // prev band input for dry delay
    double dryPrevIn_[2][kNumBands] = {{0,0,0},{0,0,0}};

    // Auto-gain state
    double agPdry_ = 0.0;
    double agPwet_ = 0.0;
    double agGain_ = 1.0;
    double agGainSmooth_ = 1.0;

    // Tone filter states (TPT-SVF LP/HP for shelving) per channel
    SvfState toneLp_[2]; // 250 Hz
    SvfState toneHp_[2]; // 9000 Hz? use as HP via SVF

    // Helper functions
    static void svfStep(double x, double fc, double fs, SvfState &st,
                        double &lp, double &hp, double &ap);
    static double clampd(double v, double lo, double hi);

    // Antiderivatives for waveshapers
    static void adaaF_satur8(double u, double &f, double &F1, double &F2);
    static void adaaF_sine(double u, double gamma, double &f, double &F1, double &F2);
    static void adaaF_even(double u, double &f, double &F1, double &F2);
};

#endif // TSROSSA_HYPE_PROCESSOR_64_H
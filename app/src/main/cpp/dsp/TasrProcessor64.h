#ifndef TSROSSA_TASR_PROCESSOR64_H
#define TSROSSA_TASR_PROCESSOR64_H

#include <atomic>
#include <cmath>
#include <cstdint>

// TASR v1 constants (adaptive tonal balance processor, clean-room implementation).
inline constexpr int kTasrNumBands = 8;
inline constexpr double kTasrBandHz[kTasrNumBands] = {
    45.0, 100.0, 250.0, 630.0, 1600.0, 3800.0, 8500.0, 16000.0
};
inline constexpr double kTasrReconHz[kTasrNumBands] = {
    70.0, 100.0, 250.0, 630.0, 1600.0, 3800.0, 8500.0, 12000.0
};
inline constexpr double kTasrQ = 1.0;

enum TasrFilterKind : int {
    TASR_FILTER_LOW_SHELF = 0,
    TASR_FILTER_BELL = 1,
    TASR_FILTER_HIGH_SHELF = 2
};

/**
 * Unified TPT-SVF reconstruction coefficients.
 * Output: y = d * x + c1 * v1 + c2 * v2
 * - Bell:       d = 1,   c1 = k(A^2 - 1),       c2 = 0
 * - Low shelf:  d = 1,   c1 = k(A - 1),         c2 = A^2 - 1
 * - High shelf: d = A^2, c1 = k(1 - A)A,        c2 = 1 - A^2
 * With 0 dB gain, d = 1 and c1 = c2 = 0, so y == x exactly.
 */
struct TasrSvfCoeffs {
    double a1 = 1.0;
    double a2 = 0.0;
    double a3 = 0.0;
    double k = 0.0;
    double d = 1.0;
    double c1 = 0.0;
    double c2 = 0.0;
};

struct TasrSvfState {
    double ic1 = 0.0;
    double ic2 = 0.0;
};

/** Builds TPT-SVF coefficients using A. Simper's topology-preserving formulation. */
TasrSvfCoeffs tasrMakeReconCoeffs(int kind, double fc, double q, double gainDb, double fs);

/** Processes one sample through a TPT-SVF reconstruction filter (zero allocation). */
inline double tasrProcessSvf(double x, const TasrSvfCoeffs &c, TasrSvfState &s) {
    const double v3 = x - s.ic2;
    const double v1 = c.a1 * s.ic1 + c.a2 * v3;
    const double v2 = s.ic2 + c.a2 * s.ic1 + c.a3 * v3;
    s.ic1 = 2.0 * v1 - s.ic1;
    s.ic2 = 2.0 * v2 - s.ic2;
    return c.d * x + c.c1 * v1 + c.c2 * v2;
}

/** Exact digital magnitude response in dB of the TPT-SVF filter at freqHz. */
double tasrReconMagnitudeDb(const TasrSvfCoeffs &c, double freqHz, double fs);

struct TasrAnalysisCoeffs {
    double a1 = 1.0;
    double a2 = 0.0;
    double a3 = 0.0;
    double k = 1.0;
};

/** Analysis band filters: B1 lowpass, B2..B7 bandpass (Q=1), B8 highpass. */
TasrAnalysisCoeffs tasrMakeAnalysisCoeffs(int band, double fs);

/** Processes one sample through an analysis band filter. */
inline double tasrProcessAnalysis(double x, int band, const TasrAnalysisCoeffs &c, TasrSvfState &s) {
    const double v3 = x - s.ic2;
    const double v1 = c.a1 * s.ic1 + c.a2 * v3;
    const double v2 = s.ic2 + c.a2 * s.ic1 + c.a3 * v3;
    s.ic1 = 2.0 * v1 - s.ic1;
    s.ic2 = 2.0 * v2 - s.ic2;
    if (band == 0) return v2;                                  // lowpass
    if (band == kTasrNumBands - 1) return x - c.k * v1 - v2;   // highpass
    return c.k * v1;                                           // unity-peak bandpass (Q=1)
}

/** Linear power gain |H(f)|^2 of analysis band filter (used for targets and tests). */
double tasrAnalysisResponse(int band, double freqHz, double fs);

struct TasrParams {
    bool enabled = false;
    double amount = 3.5;          // 0..10, A = min(1, amount / 7)
    double gmaxDb = 3.0;          // 3 or 6 dB
    double attackMs = 80.0;       // 80 ms default
    double releaseMs = 600.0;     // 600 ms default
    double toneLowsDb = 0.0;      // -6..+6 dB target offset
    double toneLoMidsDb = 0.0;
    double toneHiMidsDb = 0.0;
    double toneHighsDb = 0.0;
};

/**
 * TasrProcessor64 v1 (clean-room adaptive tonal balance processor).
 * Double precision, stereo, zero allocation and zero locks on processBlock().
 * Operates on normalized full-scale samples in [-1, 1].
 */
class TasrProcessor64 {
public:
    static constexpr double kEnergyTauSec = 0.050;
    static constexpr double kInputPowerTauSec = 0.010;
    static constexpr double kSilencePower = 1e-6; // -60 dBFS
    static constexpr double kTickSec = 0.0013;     // ~1.3 ms control tick
    static constexpr double kBypassRampSec = 0.008;
    static constexpr double kTrimTauSec = 2.0;
    static constexpr double kTrimMaxDb = 3.0;
    static constexpr double kGainMaxDb = 6.0;
    static constexpr double kEmptyBandDb = 24.0;

    TasrProcessor64();

    // Lock-free parameters written from the control/JNI thread.
    std::atomic<bool> enabled{false};
    std::atomic<double> amount{3.5};
    std::atomic<double> gmaxDb{3.0};
    std::atomic<double> attackMs{80.0};
    std::atomic<double> releaseMs{600.0};
    std::atomic<double> toneLowsDb{0.0};
    std::atomic<double> toneLoMidsDb{0.0};
    std::atomic<double> toneHiMidsDb{0.0};
    std::atomic<double> toneHighsDb{0.0};

    void prepare(double sampleRate, int maxBlockFrames = 4096);
    void resetState();
    void applyParams(const TasrParams &p);
    void readParams(TasrParams &p) const;

    /** Real-time stereo processing. Input is normalized [-1, 1]. With Amount 0 the buffer is untouched. */
    void processBlock(double *left, double *right, int numFrames);

    /** True if active or still ramping out its 8 ms bypass ramp (audio thread only). */
    bool isEngaged() const;
    double bypassMixForTest() const { return bypassMix_; }

    // Test/diagnostic accessors (audio thread safe: called from same thread in tests).
    void analyzeBlockForTest(const double *left, const double *right, int numFrames);
    double bandLevelDbForTest(int band) const;
    double bandEnergyForTest(int band) const { return bandEnergy_[band]; }
    double totalInputPowerForTest() const { return totalPower_; }
    double bandGainDbForTest(int band) const { return smoothedGainDb_[band]; }
    double targetBandGainDbForTest(int band) const { return desiredGainDb_[band]; }
    double trimGainDbForTest() const { return trimDb_; }
    double matrixEntryForTest(int rowBand, int colFilter) const { return matrix_[rowBand][colFilter]; }
    void mapDesiredGainsForTest(const double *G, double *outGainDb) const;
    double sampleRate() const { return sampleRate_; }

    static double clampAmount(double v) { return clamp(v, 0.0, 10.0); }

private:
    static double clamp(double v, double lo, double hi) {
        if (v < lo) return lo;
        if (v > hi) return hi;
        return v;
    }

    void analyzeSample(double l, double r);
    void updateControlTick();
    void computeMatrixAndPinv();
    static int filterKindForBand(int band);
    static TasrSvfCoeffs zeroGainReconCoeff(int band, double fs);
    void resetControlState();

    double sampleRate_ = 48000.0;
    int maxBlockFrames_ = 4096;
    double energyCoeff_ = 0.0007;
    double inputPowerCoeff_ = 0.0021;
    double trimPowerCoeff_ = 0.0;
    double bypassStep_ = 0.0026;
    int tickFrames_ = 62;
    int tickSamplesRemaining_ = 0;
    bool runtimeReady_ = false;

    TasrAnalysisCoeffs analysisCoeffs_[kTasrNumBands];
    TasrSvfState analysisState_[kTasrNumBands][2];
    double bandEnergy_[kTasrNumBands]{};
    double bandLevelDb_[kTasrNumBands]{};
    double totalPower_ = 0.0;

    // Adaptation state.
    double matrix_[kTasrNumBands][kTasrNumBands]{};
    double pinv_[kTasrNumBands][kTasrNumBands]{};
    double desiredGainDb_[kTasrNumBands]{};
    double smoothedGainDb_[kTasrNumBands]{};
    double prevBandLevelDb_[kTasrNumBands]{};
    bool prevLevelValid_[kTasrNumBands]{};
    double attackCoeff_[kTasrNumBands]{};
    double releaseCoeff_[kTasrNumBands]{};
    double lastAttackMs_ = -1.0;
    double lastReleaseMs_ = -1.0;

    // Reconstruction filters (per band, stereo state).
    TasrSvfCoeffs reconCur_[kTasrNumBands]{};
    TasrSvfCoeffs reconStep_[kTasrNumBands]{};
    TasrSvfState reconState_[kTasrNumBands][2];

    // Wideband level trim (2 s constant, max +/-3 dB).
    double inputTrimPower_ = 0.0;
    double outputTrimPower_ = 0.0;
    double trimDb_ = 0.0;
    double trimLinCur_ = 1.0;
    double trimLinStep_ = 0.0;

    // Internal 8 ms bypass ramp.
    double bypassMix_ = 0.0;
};

#endif // TSROSSA_TASR_PROCESSOR64_H

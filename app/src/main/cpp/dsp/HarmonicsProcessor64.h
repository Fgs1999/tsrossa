#ifndef TSROSSA_HARMONICS_PROCESSOR64_H
#define TSROSSA_HARMONICS_PROCESSOR64_H

#include <atomic>
#include <cmath>
#include <cstdint>

enum HarmonicsDriveType : int {
    HARMONICS_DRIVE_SOLID = 0,
    HARMONICS_DRIVE_TRANSF = 1,
    HARMONICS_DRIVE_MASTER = 2,
    HARMONICS_DRIVE_TUBE = 3,
    HARMONICS_DRIVE_MODERN = 4
};

enum HarmonicsFilterPosition : int {
    HARMONICS_FILTER_PRE = 0,
    HARMONICS_FILTER_POST = 1
};

/** Plain-data parameter snapshot (safe to copy between threads when wrapped externally). */
struct HarmonicsParams {
    int driveType = HARMONICS_DRIVE_SOLID;
    double inputGainDb = 0.0;
    double drive = 0.5;
    double character = 0.0;
    bool dynamicsEnabled = true;
    double dynamics = 0.0;
    int filterPosition = HARMONICS_FILTER_PRE;
    double lowCutHz = 10.0;
    int lowCutPoles = 1;
    double highCutHz = 20000.0;
    int highCutPoles = 1;
    double dryWet = 1.0;
    double outputGainDb = 0.0;
    bool autoGainCompensation = false;
};

/** Lock-free telemetry read by the UI bridge without blocking the isochronous thread. */
struct HarmonicsTelemetry {
    std::atomic<double> inputVuDbL{-180.0};
    std::atomic<double> inputVuDbR{-180.0};
    std::atomic<double> outputPeakDbL{-180.0};
    std::atomic<double> outputPeakDbR{-180.0};
    std::atomic<double> thdPercentL{0.0};
    std::atomic<double> thdPercentR{0.0};
    std::atomic<double> dtcGainDb{0.0};
    std::atomic<double> outputPeakDb{-180.0};
};

struct HarmonicsOnePoleSmoother {
    double cur = 0.0;
    double tgt = 0.0;
    double coeff = 1.0;

    void setCoeff(double tauSeconds, double sampleRate) {
        if (tauSeconds < 1e-6) tauSeconds = 1e-6;
        if (sampleRate <= 0.0) sampleRate = 48000.0;
        coeff = 1.0 - std::exp(-1.0 / (tauSeconds * sampleRate));
    }

    void reset(double value) { cur = value; tgt = value; }
    void setTarget(double value) { tgt = value; }

    double tick() {
        if (cur != tgt) {
            const double d = tgt - cur;
            const double eps = 1e-9 * (1.0 + (tgt < 0.0 ? -tgt : tgt));
            if (d > -eps && d < eps) {
                cur = tgt;
            } else {
                cur += coeff * d;
            }
        }
        return cur;
    }
};

/**
 * HarmonicsProcessor64
 * Clean-room analog-style harmonic saturator with dynamic transient control (DTC).
 * All processing is IEEE-754 double, stereo-linked, and zero-allocation on processBlock().
 * Inspired by the functional idea of analog harmonic processors; original implementation (Apache-2.0).
 */
class HarmonicsProcessor64 {
public:
    static constexpr int kMaxLookahead = 512;
    static constexpr int kMaxDryDelay = 513;

    HarmonicsProcessor64();

    // Configuration (written from control thread, lock-free; read by audio thread).
    std::atomic<bool> enabled{false};
    std::atomic<int> driveType{HARMONICS_DRIVE_SOLID};
    std::atomic<double> inputGainDb{0.0};
    std::atomic<double> drive{0.5};
    std::atomic<double> character{0.0};
    std::atomic<bool> dynamicsEnabled{true};
    std::atomic<double> dynamicsBeta{0.0};
    std::atomic<int> filterPosition{HARMONICS_FILTER_PRE};
    std::atomic<double> lowCutHz{10.0};
    std::atomic<int> lowCutPoles{1};
    std::atomic<double> highCutHz{20000.0};
    std::atomic<int> highCutPoles{1};
    std::atomic<double> dryWet{1.0};
    std::atomic<double> outputGainDb{0.0};
    std::atomic<bool> autoGainCompensation{false};

    HarmonicsTelemetry telemetry;

    // Recalculates coefficients and clears internal delay lines. No heap allocation.
    void prepare(double sampleRate, int maxBlockFrames = 4096);
    void resetState();

    // Real-time stereo processing. When enabled == false, buffers are untouched (bit-exact bypass).
    void processBlock(double *left, double *right, int numFrames);

    // Convenience helpers for non-real-time callers / tests.
    void applyParams(const HarmonicsParams &p);
    void readParams(HarmonicsParams &p) const;

    int lookaheadSamples() const { return lookaheadSamples_; }
    double sampleRate() const { return sampleRate_; }

private:
    struct CutCoeffs {
        bool bypass = true;
        int poles = 1;
        double G1 = 0.0;   // one-pole TPT
        double a1 = 0.0;   // SVF TPT
        double a2 = 0.0;
        double a3 = 0.0;
        double k = 1.4142135623730951;
    };
    struct CutState {
        double s1p = 0.0;
        double svfS1 = 0.0;
        double svfS2 = 0.0;
    };

    double sampleRate_ = 48000.0;
    int maxBlockFrames_ = 4096;
    int lookaheadSamples_ = 48;
    int dryDelayLen_ = 49;

    // Fixed coefficients for the current sample rate.
    double rdc_ = 0.9993;
    double tubeG1_ = 0.0;
    double lfShelfG1_ = 0.0;
    double lfShelfLin_ = 1.333521432163324;
    double lfShelfInvFactor_ = -0.25;
    double alphaVuAtt_ = 0.0021;
    double alphaVuRel_ = 0.00007;
    double alphaOutRel_ = 0.00007;
    double alphaFit_ = 0.0004;
    double alphaThd_ = 0.00014;
    double alphaDtcAtt_ = 0.052;
    double alphaDtcRel_ = 0.00104;
    double alphaDtcSlow_ = 0.000069;
    double alphaDtcSm_ = 0.041;
    double alphaAgPow_ = 0.000052;
    double alphaAgSm_ = 0.000416;
    double dtcMinBetaPos_ = 0.251188643150958;
    double dtcMaxBetaPos_ = 7.943282347242816;
    double dtcMinBetaNeg_ = 0.125892541179417;
    double dtcMaxBetaNeg_ = 3.981071705534973;

    // Per-sample parameter smoothers.
    HarmonicsOnePoleSmoother sInputGainDb_;
    HarmonicsOnePoleSmoother sDrive_;
    HarmonicsOnePoleSmoother sCharacter_;
    HarmonicsOnePoleSmoother sDynamics_;
    HarmonicsOnePoleSmoother sDryWet_;
    HarmonicsOnePoleSmoother sOutputGainDb_;
    HarmonicsOnePoleSmoother sLowCutHz_;
    HarmonicsOnePoleSmoother sHighCutHz_;

    // Coefficient caches (avoid transcendentals when controls are stationary).
    double lastInputGainDb_ = 1e99;
    double inputGainLin_ = 1.0;
    double lastOutputGainDb_ = 1e99;
    double outputGainLin_ = 1.0;
    double lastCharacter_ = 1e99;
    int lastTiltModel_ = -1;
    double tiltSqrtK_ = 1.0;
    double tiltCoeff_ = 0.0;
    double tiltGp_ = 0.0;
    double compSqrtK_ = 1.0;
    double compCoeff_ = 0.0;
    double compGp_ = 0.0;
    double lastDrive_ = 1e99;
    int lastDriveModel_ = -1;
    double driveG_ = 1.0;
    double masterEta_ = 0.0;
    double lastLowCutHz_ = -1.0;
    int lastLowCutPoles_ = -1;
    bool lastLowCutBypass_ = true;
    CutCoeffs lowCutCoeff_;
    double lastHighCutHz_ = -1.0;
    int lastHighCutPoles_ = -1;
    bool lastHighCutBypass_ = true;
    CutCoeffs highCutCoeff_;

    // Filter states: [channel].
    CutState lowPre_[2];
    CutState highPre_[2];
    CutState lowPost_[2];
    CutState highPost_[2];
    double tiltPreS_[2] = {0.0, 0.0};
    double tiltCompS_[2] = {0.0, 0.0};
    double lfPreS_[2] = {0.0, 0.0};
    double lfPostS_[2] = {0.0, 0.0};

    // ADAA2 / saturator states.
    double uPrev1_[2] = {0.0, 0.0};
    double uPrev2_[2] = {0.0, 0.0};
    double evenWPrev_[2] = {0.0, 0.0};
    double evenYPrev_[2] = {0.0, 0.0};
    double tubeLpS_[2] = {0.0, 0.0};
    double xRefPrev_[2] = {0.0, 0.0};

    // DTC states.
    double pFastIn_ = 0.0;
    double pFastSt_ = 0.0;
    double pSlowIn_ = 0.0;
    double pSlowSt_ = 0.0;
    double dtcGainSm_ = 1.0;
    double dtcRing_[2][kMaxLookahead];
    int dtcIdx_ = 0;

    // Dry phase-alignment delay.
    double dryRing_[2][kMaxDryDelay];
    int dryIdx_ = 0;

    // THD estimator per channel.
    double thdSxy_[2] = {0.0, 0.0};
    double thdSxx_[2] = {0.0, 0.0};
    double thdPd_[2] = {0.0, 0.0};
    double thdPf_[2] = {0.0, 0.0};

    // Optional slow RMS auto-gain.
    double agPdry_ = 0.0;
    double agPwet_ = 0.0;
    double agGainSm_ = 1.0;

    // Meter followers.
    double inputVuLin_[2] = {0.0, 0.0};
    double outputPeakLin_[2] = {0.0, 0.0};

    static double clampd(double v, double lo, double hi);
    static double dbToLin(double db);

    static CutCoeffs makeCutCoeffs(double fc, int poles, double sampleRate, bool bypass);
    static double onePoleLp(double x, double G1, double &s);
    static double onePoleHp(double x, double G1, double &s);
    static void svfStep(double x, const CutCoeffs &c, double &s1, double &s2, double &lp, double &hp);
    static double applyLowCut(double x, const CutCoeffs &c, CutState &st);
    static double applyHighCut(double x, const CutCoeffs &c, CutState &st);

    void updateTiltCoefficients(double chi, int model);
    void updateDriveCoefficients(double d, int model);
    void updateCutCoefficients(double lowHz, double highHz, int lowPoles, int highPoles, double fs);
};

#endif // TSROSSA_HARMONICS_PROCESSOR64_H

#include "HarmonicsProcessor64.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr double kPiD = 3.14159265358979323846;
constexpr double kSqrt2 = 1.4142135623730951;
constexpr double kAdaaEps = 1e-5;

inline int clampInt(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

inline void updateVuMeter(double &env, double absVal, double attCoeff, double relCoeff) {
    if (absVal > env) {
        env += attCoeff * (absVal - env);
    } else {
        env += relCoeff * (absVal - env);
    }
}

inline void updatePowerEnv(double &env, double target, double attCoeff, double relCoeff) {
    if (target > env) {
        env += attCoeff * (target - env);
    } else {
        env += relCoeff * (target - env);
    }
}

inline double toDb(double linear) {
    return 20.0 * std::log10(std::max(linear, 1e-9));
}
} // namespace

HarmonicsProcessor64::HarmonicsProcessor64() {
    resetState();
}

double HarmonicsProcessor64::clampd(double v, double lo, double hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

double HarmonicsProcessor64::dbToLin(double db) {
    return std::pow(10.0, db / 20.0);
}

void HarmonicsProcessor64::resetState() {
    for (int c = 0; c < 2; ++c) {
        lowPre_[c] = CutState{};
        highPre_[c] = CutState{};
        lowPost_[c] = CutState{};
        highPost_[c] = CutState{};
        tiltPreS_[c] = 0.0;
        tiltCompS_[c] = 0.0;
        lfPreS_[c] = 0.0;
        lfPostS_[c] = 0.0;
        uPrev1_[c] = 0.0;
        uPrev2_[c] = 0.0;
        evenWPrev_[c] = 0.0;
        evenYPrev_[c] = 0.0;
        tubeLpS_[c] = 0.0;
        xRefPrev_[c] = 0.0;
        thdSxy_[c] = 0.0;
        thdSxx_[c] = 0.0;
        thdPd_[c] = 0.0;
        thdPf_[c] = 0.0;
        inputVuLin_[c] = 0.0;
        outputPeakLin_[c] = 0.0;
        for (int i = 0; i < kMaxLookahead; ++i) dtcRing_[c][i] = 0.0;
        for (int i = 0; i < kMaxDryDelay; ++i) dryRing_[c][i] = 0.0;
    }
    pFastIn_ = 0.0;
    pFastSt_ = 0.0;
    pSlowIn_ = 0.0;
    pSlowSt_ = 0.0;
    dtcGainSm_ = 1.0;
    dtcIdx_ = 0;
    dryIdx_ = 0;
    agPdry_ = 0.0;
    agPwet_ = 0.0;
    agGainSm_ = 1.0;

    lastInputGainDb_ = 1e99;
    lastOutputGainDb_ = 1e99;
    lastCharacter_ = 1e99;
    lastTiltModel_ = -1;
    lastDrive_ = 1e99;
    lastDriveModel_ = -1;
    lastLowCutHz_ = -1.0;
    lastLowCutPoles_ = -1;
    lastLowCutBypass_ = true;
    lastHighCutHz_ = -1.0;
    lastHighCutPoles_ = -1;
    lastHighCutBypass_ = true;

    inputGainLin_ = 1.0;
    outputGainLin_ = 1.0;
    tiltSqrtK_ = 1.0;
    tiltCoeff_ = 0.0;
    tiltGp_ = 0.0;
    compSqrtK_ = 1.0;
    compCoeff_ = 0.0;
    compGp_ = 0.0;
    driveG_ = 1.0;
    masterEta_ = 0.0;

    sInputGainDb_.reset(clampd(inputGainDb.load(std::memory_order_relaxed), -24.0, 24.0));
    sDrive_.reset(clampd(drive.load(std::memory_order_relaxed), 0.0, 1.0));
    sCharacter_.reset(clampd(character.load(std::memory_order_relaxed), -1.0, 1.0));
    sDynamics_.reset(clampd(dynamicsBeta.load(std::memory_order_relaxed), -1.0, 1.5));
    sDryWet_.reset(clampd(dryWet.load(std::memory_order_relaxed), 0.0, 1.0));
    sOutputGainDb_.reset(clampd(outputGainDb.load(std::memory_order_relaxed), -24.0, 24.0));
    sLowCutHz_.reset(clampd(lowCutHz.load(std::memory_order_relaxed), 10.0, 400.0));
    sHighCutHz_.reset(clampd(highCutHz.load(std::memory_order_relaxed), 200.0, 20000.0));

    telemetry.inputVuDbL.store(-180.0, std::memory_order_relaxed);
    telemetry.inputVuDbR.store(-180.0, std::memory_order_relaxed);
    telemetry.outputPeakDbL.store(-180.0, std::memory_order_relaxed);
    telemetry.outputPeakDbR.store(-180.0, std::memory_order_relaxed);
    telemetry.outputPeakDb.store(-180.0, std::memory_order_relaxed);
    telemetry.thdPercentL.store(0.0, std::memory_order_relaxed);
    telemetry.thdPercentR.store(0.0, std::memory_order_relaxed);
    telemetry.dtcGainDb.store(0.0, std::memory_order_relaxed);
}

void HarmonicsProcessor64::prepare(double sampleRate, int maxBlockFrames) {
    if (sampleRate <= 0.0) sampleRate = 48000.0;
    if (maxBlockFrames <= 0) maxBlockFrames = 4096;
    sampleRate_ = sampleRate;
    maxBlockFrames_ = maxBlockFrames;

    lookaheadSamples_ = static_cast<int>(std::llround(0.001 * sampleRate_));
    lookaheadSamples_ = clampInt(lookaheadSamples_, 1, kMaxLookahead);
    dryDelayLen_ = lookaheadSamples_ + 1;
    if (dryDelayLen_ > kMaxDryDelay) dryDelayLen_ = kMaxDryDelay;

    rdc_ = std::exp(-2.0 * kPiD * 5.0 / sampleRate_);

    // TUBE output soft LPF at 16 kHz (limited to 0.45 fs).
    {
        const double fc = std::min(16000.0, 0.45 * sampleRate_);
        const double g = std::tan(kPiD * fc / sampleRate_);
        tubeG1_ = g / (1.0 + g);
    }

    // TRANSF magnetic-core low-frequency shelf at 180 Hz (+2.5 dB before, exact inverse after).
    {
        const double g = std::tan(kPiD * 180.0 / sampleRate_);
        lfShelfG1_ = g / (1.0 + g);
        lfShelfLin_ = dbToLin(2.5);
        lfShelfInvFactor_ = (1.0 / lfShelfLin_) - 1.0;
    }

    const double fs = sampleRate_;
    alphaVuAtt_ = 1.0 - std::exp(-1.0 / (0.010 * fs));
    alphaVuRel_ = 1.0 - std::exp(-1.0 / (0.300 * fs));
    alphaOutRel_ = 1.0 - std::exp(-1.0 / (0.300 * fs));
    alphaFit_ = 1.0 - std::exp(-1.0 / (0.050 * fs));
    alphaThd_ = 1.0 - std::exp(-1.0 / (0.150 * fs));
    alphaDtcAtt_ = 1.0 - std::exp(-1.0 / (0.0004 * fs));
    alphaDtcRel_ = 1.0 - std::exp(-1.0 / (0.020 * fs));
    alphaDtcSlow_ = 1.0 - std::exp(-1.0 / (0.300 * fs));
    alphaDtcSm_ = 1.0 - std::exp(-1.0 / (0.0005 * fs));
    alphaAgPow_ = 1.0 - std::exp(-1.0 / (0.400 * fs));
    alphaAgSm_ = 1.0 - std::exp(-1.0 / (0.050 * fs));

    dtcMinBetaPos_ = dbToLin(-12.0);
    dtcMaxBetaPos_ = dbToLin(18.0);
    dtcMinBetaNeg_ = dbToLin(-18.0);
    dtcMaxBetaNeg_ = dbToLin(12.0);

    sInputGainDb_.setCoeff(0.015, fs);
    sDrive_.setCoeff(0.010, fs);
    sCharacter_.setCoeff(0.015, fs);
    sDynamics_.setCoeff(0.010, fs);
    sDryWet_.setCoeff(0.010, fs);
    sOutputGainDb_.setCoeff(0.015, fs);
    sLowCutHz_.setCoeff(0.015, fs);
    sHighCutHz_.setCoeff(0.015, fs);

    resetState();
}

void HarmonicsProcessor64::applyParams(const HarmonicsParams &p) {
    driveType.store(clampInt(p.driveType, 0, 4), std::memory_order_release);
    inputGainDb.store(clampd(p.inputGainDb, -24.0, 24.0), std::memory_order_release);
    drive.store(clampd(p.drive, 0.0, 1.0), std::memory_order_release);
    character.store(clampd(p.character, -1.0, 1.0), std::memory_order_release);
    dynamicsEnabled.store(p.dynamicsEnabled, std::memory_order_release);
    dynamicsBeta.store(clampd(p.dynamics, -1.0, 1.5), std::memory_order_release);
    filterPosition.store(p.filterPosition == HARMONICS_FILTER_POST ? HARMONICS_FILTER_POST : HARMONICS_FILTER_PRE,
                         std::memory_order_release);
    lowCutHz.store(clampd(p.lowCutHz, 10.0, 400.0), std::memory_order_release);
    lowCutPoles.store(clampInt(p.lowCutPoles, 1, 3), std::memory_order_release);
    highCutHz.store(clampd(p.highCutHz, 200.0, 20000.0), std::memory_order_release);
    highCutPoles.store(clampInt(p.highCutPoles, 1, 3), std::memory_order_release);
    dryWet.store(clampd(p.dryWet, 0.0, 1.0), std::memory_order_release);
    outputGainDb.store(clampd(p.outputGainDb, -24.0, 24.0), std::memory_order_release);
    autoGainCompensation.store(p.autoGainCompensation, std::memory_order_release);
}

void HarmonicsProcessor64::readParams(HarmonicsParams &p) const {
    p.driveType = driveType.load(std::memory_order_acquire);
    p.inputGainDb = inputGainDb.load(std::memory_order_acquire);
    p.drive = drive.load(std::memory_order_acquire);
    p.character = character.load(std::memory_order_acquire);
    p.dynamicsEnabled = dynamicsEnabled.load(std::memory_order_acquire);
    p.dynamics = dynamicsBeta.load(std::memory_order_acquire);
    p.filterPosition = filterPosition.load(std::memory_order_acquire);
    p.lowCutHz = lowCutHz.load(std::memory_order_acquire);
    p.lowCutPoles = lowCutPoles.load(std::memory_order_acquire);
    p.highCutHz = highCutHz.load(std::memory_order_acquire);
    p.highCutPoles = highCutPoles.load(std::memory_order_acquire);
    p.dryWet = dryWet.load(std::memory_order_acquire);
    p.outputGainDb = outputGainDb.load(std::memory_order_acquire);
    p.autoGainCompensation = autoGainCompensation.load(std::memory_order_acquire);
}

HarmonicsProcessor64::CutCoeffs HarmonicsProcessor64::makeCutCoeffs(
    double fc, int poles, double sampleRate, bool bypass) {
    CutCoeffs c;
    c.bypass = bypass;
    c.poles = clampInt(poles, 1, 3);
    if (bypass) return c;

    const double maxFc = 0.45 * sampleRate;
    fc = clampd(fc, 1e-3, maxFc);
    double g = std::tan(kPiD * fc / sampleRate);
    if (!std::isfinite(g) || g <= 0.0) g = 1e-6;
    c.G1 = g / (1.0 + g);
    c.k = (c.poles == 2) ? kSqrt2 : 1.0;
    const double denom = 1.0 + g * (g + c.k);
    c.a1 = 1.0 / denom;
    c.a2 = g * c.a1;
    c.a3 = g * c.a2;
    return c;
}

double HarmonicsProcessor64::onePoleLp(double x, double G1, double &s) {
    const double v = (x - s) * G1;
    const double lp = v + s;
    s = lp + v;
    return lp;
}

double HarmonicsProcessor64::onePoleHp(double x, double G1, double &s) {
    const double lp = onePoleLp(x, G1, s);
    return x - lp;
}

void HarmonicsProcessor64::svfStep(double x, const CutCoeffs &c, double &s1, double &s2,
                                   double &lp, double &hp) {
    const double v3 = x - s2;
    const double v1 = c.a1 * s1 + c.a2 * v3;
    const double v2 = s2 + c.a2 * s1 + c.a3 * v3;
    s1 = 2.0 * v1 - s1;
    s2 = 2.0 * v2 - s2;
    lp = v2;
    hp = x - c.k * v1 - v2;
}

double HarmonicsProcessor64::applyLowCut(double x, const CutCoeffs &c, CutState &st) {
    if (c.bypass) return x;
    if (c.poles == 1) {
        return onePoleHp(x, c.G1, st.s1p);
    }
    if (c.poles == 2) {
        double lp = 0.0, hp = 0.0;
        svfStep(x, c, st.svfS1, st.svfS2, lp, hp);
        return hp;
    }
    double y = onePoleHp(x, c.G1, st.s1p);
    double lp = 0.0, hp = 0.0;
    svfStep(y, c, st.svfS1, st.svfS2, lp, hp);
    return hp;
}

double HarmonicsProcessor64::applyHighCut(double x, const CutCoeffs &c, CutState &st) {
    if (c.bypass) return x;
    if (c.poles == 1) {
        return onePoleLp(x, c.G1, st.s1p);
    }
    if (c.poles == 2) {
        double lp = 0.0, hp = 0.0;
        svfStep(x, c, st.svfS1, st.svfS2, lp, hp);
        return lp;
    }
    double y = onePoleLp(x, c.G1, st.s1p);
    double lp = 0.0, hp = 0.0;
    svfStep(y, c, st.svfS1, st.svfS2, lp, hp);
    return lp;
}

namespace {
// Closed-form primitive evaluators, specialized so stationary paths skip unused functions.
template <int Prim> struct PrimOps;

template <> struct PrimOps<0> {
    // Odd algebraic: f(u) = u / sqrt(1+u^2)
    static inline double f(double u) {
        return u / std::sqrt(1.0 + u * u);
    }
    static inline double F1(double u) {
        return std::sqrt(1.0 + u * u);
    }
    static inline double F2(double u) {
        const double su = std::sqrt(1.0 + u * u);
        return 0.5 * (u * su + std::asinh(u));
    }
};

template <> struct PrimOps<1> {
    // Even bounded: f(u) = u^2 / (1+u^2)
    static inline double f(double u) {
        return (u * u) / (1.0 + u * u);
    }
    static inline double F1(double u) {
        return u - std::atan(u);
    }
    static inline double F2(double u) {
        const double uu = u * u;
        const double at = std::atan(u);
        return 0.5 * uu - u * at + 0.5 * std::log(1.0 + uu);
    }
};

template <> struct PrimOps<2> {
    // Sine fold: gamma_s = pi/2
    static inline double f(double u) {
        const double g = 0.5 * kPiD;
        return std::sin(g * u) / g;
    }
    static inline double F1(double u) {
        const double g = 0.5 * kPiD;
        return -std::cos(g * u) / (g * g);
    }
    static inline double F2(double u) {
        const double g = 0.5 * kPiD;
        return -std::sin(g * u) / (g * g * g);
    }
};

template <int Prim>
inline double adaa2Fast(double u0, double u1, double u2, double eps) {
    using Ops = PrimOps<Prim>;
    const double span = u0 - u2;
    if (std::abs(span) > eps) {
        const double F20 = Ops::F2(u0);
        const double F21 = Ops::F2(u1);
        const double F22 = Ops::F2(u2);
        const double d01 = u0 - u1;
        const double d12 = u1 - u2;
        const double d1a = (std::abs(d01) > eps) ? (F20 - F21) / d01 : Ops::F1(0.5 * (u0 + u1));
        const double d1b = (std::abs(d12) > eps) ? (F21 - F22) / d12 : Ops::F1(0.5 * (u1 + u2));
        return 2.0 * (d1a - d1b) / span;
    }
    const double ubar = 0.5 * (u0 + u2);
    const double delta = ubar - u1;
    if (std::abs(delta) > eps) {
        const double F2bar = Ops::F2(ubar);
        const double F2u1 = Ops::F2(u1);
        return (2.0 / delta) * (Ops::F1(ubar) + (F2u1 - F2bar) / delta);
    }
    return Ops::f(0.5 * (ubar + u1));
}
} // namespace

void HarmonicsProcessor64::updateTiltCoefficients(double chi, int model) {
    double pivot = 1000.0;
    double deltaMax = 6.0;
    switch (model) {
        case HARMONICS_DRIVE_SOLID: pivot = 1000.0; deltaMax = 6.0; break;
        case HARMONICS_DRIVE_TRANSF: pivot = 450.0; deltaMax = 6.0; break;
        case HARMONICS_DRIVE_MASTER: pivot = 1600.0; deltaMax = 3.5; break;
        case HARMONICS_DRIVE_TUBE: pivot = 700.0; deltaMax = 6.0; break;
        case HARMONICS_DRIVE_MODERN: pivot = 1200.0; deltaMax = 6.5; break;
        default: break;
    }
    const double gTiltDb = chi * deltaMax;
    const double tanP = std::tan(kPiD * pivot / sampleRate_);

    const double K = dbToLin(gTiltDb);
    const double sK = std::sqrt(K);
    const double gp = sK * tanP;
    tiltSqrtK_ = sK;
    tiltCoeff_ = (1.0 / sK) - sK;
    tiltGp_ = gp / (1.0 + gp);

    const double gCompDb = -0.5 * gTiltDb;
    const double Kc = dbToLin(gCompDb);
    const double sKc = std::sqrt(Kc);
    const double gpc = sKc * tanP;
    compSqrtK_ = sKc;
    compCoeff_ = (1.0 / sKc) - sKc;
    compGp_ = gpc / (1.0 + gpc);

    lastCharacter_ = chi;
    lastTiltModel_ = model;
}

void HarmonicsProcessor64::updateDriveCoefficients(double d, int model) {
    masterEta_ = d;
    switch (model) {
        case HARMONICS_DRIVE_SOLID:
            driveG_ = 0.8 + 4.5 * d * std::sqrt(d);
            break;
        case HARMONICS_DRIVE_TRANSF:
            driveG_ = 0.7 + 4.0 * d * std::sqrt(d);
            break;
        case HARMONICS_DRIVE_MASTER:
            driveG_ = 0.6 + 2.8 * std::pow(d, 1.6);
            break;
        case HARMONICS_DRIVE_TUBE:
            driveG_ = 0.9 + 5.0 * d * std::sqrt(d);
            break;
        case HARMONICS_DRIVE_MODERN:
        default:
            driveG_ = 1.0 + 5.5 * std::pow(d, 1.4);
            break;
    }
    if (!std::isfinite(driveG_) || driveG_ < 1e-6) driveG_ = 1.0;
    lastDrive_ = d;
    lastDriveModel_ = model;
}

void HarmonicsProcessor64::updateCutCoefficients(
    double lowHz, double highHz, int lowPoles, int highPoles, double fs) {
    const bool lowBypass = lowHz <= 10.5;
    const bool highBypass = highHz >= 19950.0;
    const double lowFc = clampd(lowHz, 10.0, 400.0);
    const double highFc = clampd(highHz, 200.0, std::min(20000.0, 0.45 * fs));

    if (std::abs(lowHz - lastLowCutHz_) > 1e-4 || lowPoles != lastLowCutPoles_ ||
        lowBypass != lastLowCutBypass_) {
        lowCutCoeff_ = makeCutCoeffs(lowFc, lowPoles, fs, lowBypass);
        lastLowCutHz_ = lowHz;
        lastLowCutPoles_ = lowPoles;
        lastLowCutBypass_ = lowBypass;
    }
    if (std::abs(highHz - lastHighCutHz_) > 1e-4 || highPoles != lastHighCutPoles_ ||
        highBypass != lastHighCutBypass_) {
        highCutCoeff_ = makeCutCoeffs(highFc, highPoles, fs, highBypass);
        lastHighCutHz_ = highHz;
        lastHighCutPoles_ = highPoles;
        lastHighCutBypass_ = highBypass;
    }
}

void HarmonicsProcessor64::processBlock(double *left, double *right, int numFrames) {
    if (!left || !right || numFrames <= 0) return;
    if (!enabled.load(std::memory_order_acquire)) return;

    // Refresh per-sample smoothing targets from lock-free atomics.
    sInputGainDb_.setTarget(clampd(inputGainDb.load(std::memory_order_relaxed), -24.0, 24.0));
    sDrive_.setTarget(clampd(drive.load(std::memory_order_relaxed), 0.0, 1.0));
    sCharacter_.setTarget(clampd(character.load(std::memory_order_relaxed), -1.0, 1.0));
    sDynamics_.setTarget(clampd(dynamicsBeta.load(std::memory_order_relaxed), -1.0, 1.5));
    sDryWet_.setTarget(clampd(dryWet.load(std::memory_order_relaxed), 0.0, 1.0));
    sOutputGainDb_.setTarget(clampd(outputGainDb.load(std::memory_order_relaxed), -24.0, 24.0));
    sLowCutHz_.setTarget(clampd(lowCutHz.load(std::memory_order_relaxed), 10.0, 400.0));
    sHighCutHz_.setTarget(clampd(highCutHz.load(std::memory_order_relaxed), 200.0, 20000.0));

    const double fs = sampleRate_;
    const double eps = kAdaaEps;

    double thdL = telemetry.thdPercentL.load(std::memory_order_relaxed);
    double thdR = telemetry.thdPercentR.load(std::memory_order_relaxed);
    double dtcDb = telemetry.dtcGainDb.load(std::memory_order_relaxed);

    for (int f = 0; f < numFrames; ++f) {
        // ---- Stage 1: Input gain, clean dry tap, input VU ----
        const double inDb = sInputGainDb_.tick();
        if (std::abs(inDb - lastInputGainDb_) > 1e-7) {
            inputGainLin_ = dbToLin(inDb);
            lastInputGainDb_ = inDb;
        }
        const double xInL = left[f] * inputGainLin_;
        const double xInR = right[f] * inputGainLin_;

        updateVuMeter(inputVuLin_[0], std::abs(xInL), alphaVuAtt_, alphaVuRel_);
        updateVuMeter(inputVuLin_[1], std::abs(xInR), alphaVuAtt_, alphaVuRel_);

        // ---- Stage 2: Low Cut / High Cut TPT (PRE or POST) ----
        const double lowHz = sLowCutHz_.tick();
        const double highHz = sHighCutHz_.tick();
        const int lowPoles = clampInt(lowCutPoles.load(std::memory_order_relaxed), 1, 3);
        const int highPoles = clampInt(highCutPoles.load(std::memory_order_relaxed), 1, 3);
        updateCutCoefficients(lowHz, highHz, lowPoles, highPoles, fs);

        const bool post = (filterPosition.load(std::memory_order_relaxed) == HARMONICS_FILTER_POST);
        double xPreL, xPreR;
        if (!post) {
            xPreL = applyHighCut(applyLowCut(xInL, lowCutCoeff_, lowPre_[0]), highCutCoeff_, highPre_[0]);
            xPreR = applyHighCut(applyLowCut(xInR, lowCutCoeff_, lowPre_[1]), highCutCoeff_, highPre_[1]);
        } else {
            xPreL = xInL;
            xPreR = xInR;
        }

        // ---- Stage 3: Character pre-emphasis tilt (calibrated per drive type) ----
        const double chi = clampd(sCharacter_.tick(), -1.0, 1.0);
        const int model = clampInt(driveType.load(std::memory_order_relaxed), 0, 4);
        if (std::abs(chi - lastCharacter_) > 1e-8 || model != lastTiltModel_) {
            updateTiltCoefficients(chi, model);
        }

        double xShapedL, xShapedR;
        {
            double lp = onePoleLp(xPreL, tiltGp_, tiltPreS_[0]);
            xShapedL = tiltSqrtK_ * xPreL + tiltCoeff_ * lp;
            if (model == HARMONICS_DRIVE_TRANSF) {
                const double lpl = onePoleLp(xShapedL, lfShelfG1_, lfPreS_[0]);
                xShapedL += (lfShelfLin_ - 1.0) * lpl;
            }
        }
        {
            double lp = onePoleLp(xPreR, tiltGp_, tiltPreS_[1]);
            xShapedR = tiltSqrtK_ * xPreR + tiltCoeff_ * lp;
            if (model == HARMONICS_DRIVE_TRANSF) {
                const double lpl = onePoleLp(xShapedR, lfShelfG1_, lfPreS_[1]);
                xShapedR += (lfShelfLin_ - 1.0) * lpl;
            }
        }

        // ---- Stage 4: 5 drive models with ADAA2 (single pass per primitive) ----
        const double d = clampd(sDrive_.tick(), 0.0, 1.0);
        if (std::abs(d - lastDrive_) > 1e-8 || model != lastDriveModel_) {
            updateDriveCoefficients(d, model);
        }
        const double gd = driveG_;

        const double xRefL = xRefPrev_[0];
        const double xRefR = xRefPrev_[1];
        double ySat[2];

        for (int ch = 0; ch < 2; ++ch) {
            const double x = (ch == 0) ? xShapedL : xShapedR;
            const double u = gd * x;
            const double u1 = uPrev1_[ch];
            const double u2 = uPrev2_[ch];

            const double alg = adaa2Fast<0>(u, u1, u2, eps);
            double evenDc = 0.0;
            if (model != HARMONICS_DRIVE_TRANSF) {
                const double even = adaa2Fast<1>(u, u1, u2, eps);
                evenDc = even - evenWPrev_[ch] + rdc_ * evenYPrev_[ch];
                evenWPrev_[ch] = even;
                evenYPrev_[ch] = evenDc;
            }
            double sinFold = 0.0;
            if (model == HARMONICS_DRIVE_MODERN) {
                sinFold = adaa2Fast<2>(u, u1, u2, eps);
            }

            double raw = 0.0;
            switch (model) {
                case HARMONICS_DRIVE_SOLID:
                    raw = (alg + 0.22 * evenDc) / gd;
                    break;
                case HARMONICS_DRIVE_TRANSF:
                    raw = alg / gd;
                    break;
                case HARMONICS_DRIVE_MASTER:
                    raw = ((1.0 - masterEta_) * (u1 + 0.16 * evenDc) +
                           masterEta_ * (alg + 0.10 * evenDc)) / gd;
                    break;
                case HARMONICS_DRIVE_TUBE: {
                    const double tmp = (alg + 0.45 * evenDc) / gd;
                    raw = onePoleLp(tmp, tubeG1_, tubeLpS_[ch]);
                    break;
                }
                case HARMONICS_DRIVE_MODERN:
                default:
                    raw = (0.70 * alg + 0.30 * sinFold + 0.18 * evenDc) / gd;
                    break;
            }

            uPrev2_[ch] = u1;
            uPrev1_[ch] = u;

            // Post-saturation compensation: TRANSF magnetic-flux restore + partial Character de-compensation.
            double y = raw;
            if (model == HARMONICS_DRIVE_TRANSF) {
                const double lp = onePoleLp(y, lfShelfG1_, lfPostS_[ch]);
                y += lfShelfInvFactor_ * lp;
            }
            {
                const double lp = onePoleLp(y, compGp_, tiltCompS_[ch]);
                y = compSqrtK_ * y + compCoeff_ * lp;
            }
            ySat[ch] = y;

            // ---- Stage 5: O(1) adaptive THD estimator ----
            const double xr = (ch == 0) ? xRefL : xRefR;
            const double sxy = thdSxy_[ch] + alphaFit_ * (xr * raw - thdSxy_[ch]);
            const double sxx = thdSxx_[ch] + alphaFit_ * (xr * xr - thdSxx_[ch]);
            thdSxy_[ch] = sxy;
            thdSxx_[ch] = sxx;
            const double ghat = sxy / (sxx + 1e-18);
            const double dharm = raw - ghat * xr;
            const double fund = ghat * xr;
            const double pd = thdPd_[ch] + alphaThd_ * (dharm * dharm - thdPd_[ch]);
            const double pf = thdPf_[ch] + alphaThd_ * (fund * fund - thdPf_[ch]);
            thdPd_[ch] = pd;
            thdPf_[ch] = pf;
            double thd = 100.0 * std::sqrt(std::max(0.0, pd) / (pf + 1e-18));
            if (!std::isfinite(thd)) thd = 0.0;
            if (thd > 999.0) thd = 999.0;
            if (ch == 0) thdL = thd; else thdR = thd;
        }

        xRefPrev_[0] = xShapedL;
        xRefPrev_[1] = xShapedR;

        // ---- Stage 6: Dynamic Transient Control (fixed 1 ms lookahead) ----
        const double pIn = 0.5 * (xRefL * xRefL + xRefR * xRefR);
        const double pSt = 0.5 * (ySat[0] * ySat[0] + ySat[1] * ySat[1]);
        updatePowerEnv(pFastIn_, pIn, alphaDtcAtt_, alphaDtcRel_);
        updatePowerEnv(pFastSt_, pSt, alphaDtcAtt_, alphaDtcRel_);
        pSlowIn_ += alphaDtcSlow_ * (pIn - pSlowIn_);
        pSlowSt_ += alphaDtcSlow_ * (pSt - pSlowSt_);

        const double eFastIn = std::sqrt(std::max(0.0, pFastIn_) + 1e-12);
        const double eSlowIn = std::sqrt(std::max(0.0, pSlowIn_) + 1e-12);
        const double eFastSt = std::sqrt(std::max(0.0, pFastSt_) + 1e-12);
        const double eSlowSt = std::sqrt(std::max(0.0, pSlowSt_) + 1e-12);
        const double cIn = eFastIn / eSlowIn;
        const double cSt = eFastSt / eSlowSt;

        const double beta = clampd(sDynamics_.tick(), -1.0, 1.5);
        double gRaw = 1.0;
        if (dynamicsEnabled.load(std::memory_order_relaxed)) {
            if (beta >= 0.0) {
                const double ratio = cIn / std::max(cSt, 1e-12);
                gRaw = clampd(std::pow(std::max(ratio, 1e-12), beta), dtcMinBetaPos_, dtcMaxBetaPos_);
            } else {
                gRaw = clampd(std::pow(std::max(cSt, 1e-12), 0.9 * beta), dtcMinBetaNeg_, dtcMaxBetaNeg_);
            }
        }
        dtcGainSm_ += alphaDtcSm_ * (gRaw - dtcGainSm_);
        if (!std::isfinite(dtcGainSm_) || dtcGainSm_ < 1e-6) dtcGainSm_ = 1e-6;
        dtcDb = toDb(dtcGainSm_);

        const int idx = dtcIdx_;
        const double yDtcL = dtcRing_[0][idx] * dtcGainSm_;
        const double yDtcR = dtcRing_[1][idx] * dtcGainSm_;
        dtcRing_[0][idx] = ySat[0];
        dtcRing_[1][idx] = ySat[1];
        dtcIdx_ = (idx + 1 >= lookaheadSamples_) ? 0 : (idx + 1);

        // ---- Stage 7: POST filters, phase-aligned Dry/Wet, optional auto-gain, Output Gain ----
        double yWetL, yWetR;
        if (post) {
            yWetL = applyHighCut(applyLowCut(yDtcL, lowCutCoeff_, lowPost_[0]), highCutCoeff_, highPost_[0]);
            yWetR = applyHighCut(applyLowCut(yDtcR, lowCutCoeff_, lowPost_[1]), highCutCoeff_, highPost_[1]);
        } else {
            yWetL = yDtcL;
            yWetR = yDtcR;
        }

        const int di = dryIdx_;
        const double xDryL = dryRing_[0][di];
        const double xDryR = dryRing_[1][di];
        dryRing_[0][di] = xInL;
        dryRing_[1][di] = xInR;
        dryIdx_ = (di + 1 >= dryDelayLen_) ? 0 : (di + 1);

        const double m = clampd(sDryWet_.tick(), 0.0, 1.0);
        const double dryMix = 1.0 - m;
        double mixL = dryMix * xDryL + m * yWetL;
        double mixR = dryMix * xDryR + m * yWetR;

        const bool agEnabled = autoGainCompensation.load(std::memory_order_relaxed);
        if (agEnabled || std::abs(agGainSm_ - 1.0) > 1e-12) {
            const double pDry = 0.5 * (xDryL * xDryL + xDryR * xDryR);
            const double pWet = 0.5 * (mixL * mixL + mixR * mixR);
            agPdry_ += alphaAgPow_ * (pDry - agPdry_);
            agPwet_ += alphaAgPow_ * (pWet - agPwet_);
            double targetAg = 1.0;
            if (agEnabled) {
                targetAg = std::sqrt((agPdry_ + 1e-20) / (agPwet_ + 1e-20));
                targetAg = clampd(targetAg, dbToLin(-12.0), dbToLin(12.0));
            }
            agGainSm_ += alphaAgSm_ * (targetAg - agGainSm_);
            if (!agEnabled && std::abs(agGainSm_ - 1.0) < 1e-9) agGainSm_ = 1.0;
            if (agGainSm_ != 1.0) {
                mixL *= agGainSm_;
                mixR *= agGainSm_;
            }
        }

        const double outDb = sOutputGainDb_.tick();
        if (std::abs(outDb - lastOutputGainDb_) > 1e-7) {
            outputGainLin_ = dbToLin(outDb);
            lastOutputGainDb_ = outDb;
        }
        const double yOutL = mixL * outputGainLin_;
        const double yOutR = mixR * outputGainLin_;
        left[f] = yOutL;
        right[f] = yOutR;

        // Output peak followers.
        const double absL = std::abs(yOutL);
        const double absR = std::abs(yOutR);
        if (absL > outputPeakLin_[0]) outputPeakLin_[0] = absL;
        else outputPeakLin_[0] += alphaOutRel_ * (absL - outputPeakLin_[0]);
        if (absR > outputPeakLin_[1]) outputPeakLin_[1] = absR;
        else outputPeakLin_[1] += alphaOutRel_ * (absR - outputPeakLin_[1]);
    }

    telemetry.thdPercentL.store(thdL, std::memory_order_relaxed);
    telemetry.thdPercentR.store(thdR, std::memory_order_relaxed);
    telemetry.dtcGainDb.store(dtcDb, std::memory_order_relaxed);
    telemetry.inputVuDbL.store(toDb(inputVuLin_[0]), std::memory_order_relaxed);
    telemetry.inputVuDbR.store(toDb(inputVuLin_[1]), std::memory_order_relaxed);
    const double outDbL = toDb(outputPeakLin_[0]);
    const double outDbR = toDb(outputPeakLin_[1]);
    telemetry.outputPeakDbL.store(outDbL, std::memory_order_relaxed);
    telemetry.outputPeakDbR.store(outDbR, std::memory_order_relaxed);
    telemetry.outputPeakDb.store(std::max(outDbL, outDbR), std::memory_order_relaxed);
}

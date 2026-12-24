#include "TasrProcessor64.h"

#include <algorithm>
#include <complex>

namespace {
constexpr double kPiD = 3.14159265358979323846;

inline double clampd(double v, double lo, double hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}
} // namespace

TasrSvfCoeffs tasrMakeReconCoeffs(int kind, double fc, double q, double gainDb, double fs) {
    TasrSvfCoeffs c;
    if (fs <= 0.0) fs = 48000.0;
    if (q <= 0.0) q = kTasrQ;
    const double safeFc = clampd(fc, 1.0, 0.45 * fs);
    const double A = std::pow(10.0, gainDb / 40.0);
    const double tanW = std::tan(kPiD * safeFc / fs);

    double g = tanW;
    double k = 1.0 / q;

    switch (kind) {
        case TASR_FILTER_LOW_SHELF:
            g = tanW / std::sqrt(A);
            c.d = 1.0;
            c.c1 = k * (A - 1.0);
            c.c2 = A * A - 1.0;
            break;
        case TASR_FILTER_HIGH_SHELF:
            g = tanW * std::sqrt(A);
            c.d = A * A;
            c.c1 = k * (1.0 - A) * A;
            c.c2 = 1.0 - A * A;
            break;
        case TASR_FILTER_BELL:
        default:
            g = tanW;
            k = 1.0 / (q * A);
            c.d = 1.0;
            c.c1 = k * (A * A - 1.0);
            c.c2 = 0.0;
            break;
    }

    if (!std::isfinite(g) || g <= 0.0) g = 1e-6;
    const double denom = 1.0 + g * (g + k);
    c.k = k;
    c.a1 = 1.0 / denom;
    c.a2 = g * c.a1;
    c.a3 = g * c.a2;
    if (!std::isfinite(c.a1) || !std::isfinite(c.a2) || !std::isfinite(c.a3)) {
        return TasrSvfCoeffs{};
    }
    return c;
}

double tasrReconMagnitudeDb(const TasrSvfCoeffs &c, double freqHz, double fs) {
    if (fs <= 0.0 || freqHz <= 0.0 || freqHz >= 0.5 * fs) {
        return 0.0;
    }
    const double w = 2.0 * kPiD * freqHz / fs;
    const std::complex<double> z = std::polar(1.0, w);

    // State update: [ic1'; ic2'] = A * [ic1; ic2] + B * x
    const std::complex<double> A11(2.0 * c.a1 - 1.0, 0.0);
    const std::complex<double> A12(-2.0 * c.a2, 0.0);
    const std::complex<double> A21(2.0 * c.a2, 0.0);
    const std::complex<double> A22(1.0 - 2.0 * c.a3, 0.0);
    const std::complex<double> B1(2.0 * c.a2, 0.0);
    const std::complex<double> B2(2.0 * c.a3, 0.0);

    const std::complex<double> p = z - A11;
    const std::complex<double> q = -A12;
    const std::complex<double> r = -A21;
    const std::complex<double> s = z - A22;
    const std::complex<double> det = p * s - q * r;
    if (std::abs(det) < 1e-18) {
        return 0.0;
    }

    // State response: st = (zI - A)^-1 * B
    const std::complex<double> st1 = (s * B1 - q * B2) / det;
    const std::complex<double> st2 = (-r * B1 + p * B2) / det;
    // SVF outputs from the state for unit input:
    // v1 = a1*ic1 - a2*ic2 + a2*x,  v2 = a2*ic1 + (1-a3)*ic2 + a3*x
    const std::complex<double> v1 = c.a1 * st1 - c.a2 * st2 + c.a2;
    const std::complex<double> v2 = c.a2 * st1 + (1.0 - c.a3) * st2 + c.a3;
    const std::complex<double> H = std::complex<double>(c.d, 0.0)
                                 + std::complex<double>(c.c1, 0.0) * v1
                                 + std::complex<double>(c.c2, 0.0) * v2;
    const double mag = std::abs(H);
    if (!(mag > 0.0) || !std::isfinite(mag)) {
        return -120.0;
    }
    return 20.0 * std::log10(mag);
}

TasrAnalysisCoeffs tasrMakeAnalysisCoeffs(int band, double fs) {
    TasrAnalysisCoeffs c;
    if (fs <= 0.0) fs = 48000.0;
    if (band < 0) band = 0;
    if (band >= kTasrNumBands) band = kTasrNumBands - 1;
    const double fc = clampd(kTasrBandHz[band], 1.0, 0.45 * fs);
    const double g = std::tan(kPiD * fc / fs);
    const double k = 1.0 / kTasrQ;
    const double denom = 1.0 + g * (g + k);
    c.k = k;
    c.a1 = 1.0 / denom;
    c.a2 = g * c.a1;
    c.a3 = g * c.a2;
    return c;
}

double tasrAnalysisResponse(int band, double freqHz, double fs) {
    if (fs <= 0.0 || freqHz <= 0.0 || freqHz >= 0.5 * fs) return 0.0;
    const TasrAnalysisCoeffs c = tasrMakeAnalysisCoeffs(band, fs);
    const double w = 2.0 * kPiD * freqHz / fs;
    const std::complex<double> z = std::polar(1.0, w);

    const std::complex<double> A11(2.0 * c.a1 - 1.0, 0.0);
    const std::complex<double> A12(-2.0 * c.a2, 0.0);
    const std::complex<double> A21(2.0 * c.a2, 0.0);
    const std::complex<double> A22(1.0 - 2.0 * c.a3, 0.0);
    const std::complex<double> B1(2.0 * c.a2, 0.0);
    const std::complex<double> B2(2.0 * c.a3, 0.0);

    const std::complex<double> p = z - A11;
    const std::complex<double> q = -A12;
    const std::complex<double> r = -A21;
    const std::complex<double> s = z - A22;
    const std::complex<double> det = p * s - q * r;
    if (std::abs(det) < 1e-18) return 0.0;

    const std::complex<double> st1 = (s * B1 - q * B2) / det;
    const std::complex<double> st2 = (-r * B1 + p * B2) / det;
    const std::complex<double> v1 = c.a1 * st1 - c.a2 * st2 + c.a2;
    const std::complex<double> v2 = c.a2 * st1 + (1.0 - c.a3) * st2 + c.a3;

    const int safeBand = std::max(0, std::min(kTasrNumBands - 1, band));
    std::complex<double> H;
    if (safeBand == 0) {
        H = v2;
    } else if (safeBand == kTasrNumBands - 1) {
        H = std::complex<double>(1.0, 0.0) - c.k * v1 - v2;
    } else {
        H = c.k * v1;
    }
    return std::norm(H);
}

namespace {

bool tasrSolve8(const double AIn[kTasrNumBands][kTasrNumBands], const double bIn[kTasrNumBands], double xOut[kTasrNumBands]) {
    double A[kTasrNumBands][kTasrNumBands];
    double b[kTasrNumBands];
    for (int i = 0; i < kTasrNumBands; ++i) {
        b[i] = bIn[i];
        for (int j = 0; j < kTasrNumBands; ++j) A[i][j] = AIn[i][j];
    }
    for (int col = 0; col < kTasrNumBands; ++col) {
        int pivot = col;
        for (int row = col + 1; row < kTasrNumBands; ++row) {
            if (std::abs(A[row][col]) > std::abs(A[pivot][col])) pivot = row;
        }
        if (std::abs(A[pivot][col]) < 1e-15) return false;
        if (pivot != col) {
            for (int k = col; k < kTasrNumBands; ++k) std::swap(A[col][k], A[pivot][k]);
            std::swap(b[col], b[pivot]);
        }
        const double diag = A[col][col];
        for (int row = col + 1; row < kTasrNumBands; ++row) {
            const double f = A[row][col] / diag;
            for (int k = col; k < kTasrNumBands; ++k) A[row][k] -= f * A[col][k];
            b[row] -= f * b[col];
        }
    }
    for (int row = kTasrNumBands - 1; row >= 0; --row) {
        double sum = b[row];
        for (int k = row + 1; k < kTasrNumBands; ++k) sum -= A[row][k] * xOut[k];
        xOut[row] = sum / A[row][row];
    }
    for (int i = 0; i < kTasrNumBands; ++i) {
        if (!std::isfinite(xOut[i])) return false;
    }
    return true;
}

} // namespace

TasrProcessor64::TasrProcessor64() {
    prepare(48000.0, 4096);
}

int TasrProcessor64::filterKindForBand(int band) {
    if (band <= 0) return TASR_FILTER_LOW_SHELF;
    if (band >= kTasrNumBands - 1) return TASR_FILTER_HIGH_SHELF;
    return TASR_FILTER_BELL;
}

TasrSvfCoeffs TasrProcessor64::zeroGainReconCoeff(int band, double fs) {
    return tasrMakeReconCoeffs(filterKindForBand(band), kTasrReconHz[band], kTasrQ, 0.0, fs);
}

void TasrProcessor64::prepare(double sampleRate, int maxBlockFrames) {
    if (sampleRate <= 0.0) sampleRate = 48000.0;
    if (maxBlockFrames <= 0) maxBlockFrames = 4096;
    sampleRate_ = sampleRate;
    maxBlockFrames_ = maxBlockFrames;
    energyCoeff_ = 1.0 - std::exp(-1.0 / (kEnergyTauSec * sampleRate_));
    inputPowerCoeff_ = 1.0 - std::exp(-1.0 / (kInputPowerTauSec * sampleRate_));
    trimPowerCoeff_ = 1.0 - std::exp(-1.0 / (kTrimTauSec * sampleRate_));
    bypassStep_ = 1.0 / std::max(1.0, kBypassRampSec * sampleRate_);
    tickFrames_ = std::max(1, static_cast<int>(std::llround(kTickSec * sampleRate_)));
    for (int b = 0; b < kTasrNumBands; ++b) {
        analysisCoeffs_[b] = tasrMakeAnalysisCoeffs(b, sampleRate_);
    }
    computeMatrixAndPinv();
    resetState();
}

void TasrProcessor64::resetState() {
    for (int b = 0; b < kTasrNumBands; ++b) {
        bandEnergy_[b] = 0.0;
        bandLevelDb_[b] = -120.0;
        analysisState_[b][0] = TasrSvfState{};
        analysisState_[b][1] = TasrSvfState{};
        desiredGainDb_[b] = 0.0;
        smoothedGainDb_[b] = 0.0;
        prevBandLevelDb_[b] = 0.0;
        prevLevelValid_[b] = false;
        attackCoeff_[b] = 0.0;
        releaseCoeff_[b] = 0.0;
        reconCur_[b] = zeroGainReconCoeff(b, sampleRate_);
        reconStep_[b] = TasrSvfCoeffs{};
        reconState_[b][0] = TasrSvfState{};
        reconState_[b][1] = TasrSvfState{};
    }
    totalPower_ = 0.0;
    inputTrimPower_ = 0.0;
    outputTrimPower_ = 0.0;
    trimDb_ = 0.0;
    trimLinCur_ = 1.0;
    trimLinStep_ = 0.0;
    lastAttackMs_ = -1.0;
    lastReleaseMs_ = -1.0;
    tickSamplesRemaining_ = 0;
    runtimeReady_ = false;
    bypassMix_ = 0.0;
}

void TasrProcessor64::computeMatrixAndPinv() {
    const double delta = 0.1; // dB, central difference linearization
    for (int i = 0; i < kTasrNumBands; ++i) {
        for (int j = 0; j < kTasrNumBands; ++j) {
            const int kind = filterKindForBand(j);
            const double fc = kTasrReconHz[j];
            const TasrSvfCoeffs cPlus = tasrMakeReconCoeffs(kind, fc, kTasrQ, delta, sampleRate_);
            const TasrSvfCoeffs cMinus = tasrMakeReconCoeffs(kind, fc, kTasrQ, -delta, sampleRate_);
            const double rp = tasrReconMagnitudeDb(cPlus, kTasrBandHz[i], sampleRate_);
            const double rm = tasrReconMagnitudeDb(cMinus, kTasrBandHz[i], sampleRate_);
            matrix_[i][j] = (rp - rm) / (2.0 * delta);
        }
    }

    // Normal equations with Tikhonov regularization: (M^T M + lambda I) g = M^T G
    double normal[kTasrNumBands][kTasrNumBands];
    for (int j = 0; j < kTasrNumBands; ++j) {
        for (int k = 0; k < kTasrNumBands; ++k) {
            double sum = 0.0;
            for (int i = 0; i < kTasrNumBands; ++i) sum += matrix_[i][j] * matrix_[i][k];
            normal[j][k] = sum;
        }
        normal[j][j] += 1e-6; // regularization if M is singular or near-singular
    }

    for (int j = 0; j < kTasrNumBands; ++j) {
        for (int i = 0; i < kTasrNumBands; ++i) pinv_[j][i] = 0.0;
    }
    for (int i = 0; i < kTasrNumBands; ++i) {
        double rhs[kTasrNumBands];
        for (int j = 0; j < kTasrNumBands; ++j) rhs[j] = matrix_[i][j];
        double sol[kTasrNumBands]{};
        if (tasrSolve8(normal, rhs, sol)) {
            for (int j = 0; j < kTasrNumBands; ++j) pinv_[j][i] = sol[j];
        }
    }
}

void TasrProcessor64::applyParams(const TasrParams &p) {
    enabled.store(p.enabled, std::memory_order_release);
    amount.store(clampAmount(p.amount), std::memory_order_release);
    gmaxDb.store(p.gmaxDb >= 4.5 ? 6.0 : 3.0, std::memory_order_release);
    attackMs.store(clamp(p.attackMs, 5.0, 1000.0), std::memory_order_release);
    releaseMs.store(clamp(p.releaseMs, 50.0, 5000.0), std::memory_order_release);
    toneLowsDb.store(clamp(p.toneLowsDb, -6.0, 6.0), std::memory_order_release);
    toneLoMidsDb.store(clamp(p.toneLoMidsDb, -6.0, 6.0), std::memory_order_release);
    toneHiMidsDb.store(clamp(p.toneHiMidsDb, -6.0, 6.0), std::memory_order_release);
    toneHighsDb.store(clamp(p.toneHighsDb, -6.0, 6.0), std::memory_order_release);
}

void TasrProcessor64::readParams(TasrParams &p) const {
    p.enabled = enabled.load(std::memory_order_acquire);
    p.amount = amount.load(std::memory_order_acquire);
    p.gmaxDb = gmaxDb.load(std::memory_order_acquire);
    p.attackMs = attackMs.load(std::memory_order_acquire);
    p.releaseMs = releaseMs.load(std::memory_order_acquire);
    p.toneLowsDb = toneLowsDb.load(std::memory_order_acquire);
    p.toneLoMidsDb = toneLoMidsDb.load(std::memory_order_acquire);
    p.toneHiMidsDb = toneHiMidsDb.load(std::memory_order_acquire);
    p.toneHighsDb = toneHighsDb.load(std::memory_order_acquire);
}

void TasrProcessor64::analyzeSample(double l, double r) {
    for (int b = 0; b < kTasrNumBands; ++b) {
        const double outL = tasrProcessAnalysis(l, b, analysisCoeffs_[b], analysisState_[b][0]);
        const double outR = tasrProcessAnalysis(r, b, analysisCoeffs_[b], analysisState_[b][1]);
        const double power = 0.5 * (outL * outL + outR * outR);
        bandEnergy_[b] += energyCoeff_ * (power - bandEnergy_[b]);
    }
    const double inputPower = 0.5 * (l * l + r * r);
    totalPower_ += inputPowerCoeff_ * (inputPower - totalPower_);
}

void TasrProcessor64::updateControlTick() {
    const double amountVal = clampAmount(amount.load(std::memory_order_relaxed));
    const double A = std::min(1.0, amountVal / 7.0);
    const double gmax = clamp(gmaxDb.load(std::memory_order_relaxed), 3.0, 6.0);
    const double attMs = clamp(attackMs.load(std::memory_order_relaxed), 5.0, 1000.0);
    const double relMs = clamp(releaseMs.load(std::memory_order_relaxed), 50.0, 5000.0);
    const double fs = sampleRate_;

    if (attMs != lastAttackMs_ || relMs != lastReleaseMs_) {
        const double tickSec = static_cast<double>(tickFrames_) / fs;
        for (int b = 0; b < kTasrNumBands; ++b) {
            // Bass bands are slower (up to 2x at 45 Hz).
            const double slow = clamp(std::pow(1000.0 / kTasrBandHz[b], 0.25), 1.0, 2.0);
            attackCoeff_[b] = 1.0 - std::exp(-tickSec / (attMs * 0.001 * slow));
            releaseCoeff_[b] = 1.0 - std::exp(-tickSec / (relMs * 0.001 * slow));
        }
        lastAttackMs_ = attMs;
        lastReleaseMs_ = relMs;
    }

    const bool silent = totalPower_ < kSilencePower;
    constexpr double w = 1.0 / static_cast<double>(kTasrNumBands);
    double sumL = 0.0;
    for (int b = 0; b < kTasrNumBands; ++b) {
        bandLevelDb_[b] = 10.0 * std::log10(bandEnergy_[b] + 1e-12);
        sumL += w * bandLevelDb_[b];
    }

    const double tones[4] = {
        toneLowsDb.load(std::memory_order_relaxed),
        toneLoMidsDb.load(std::memory_order_relaxed),
        toneHiMidsDb.load(std::memory_order_relaxed),
        toneHighsDb.load(std::memory_order_relaxed)
    };

    double D[kTasrNumBands];
    double meanD = 0.0;
    for (int b = 0; b < kTasrNumBands; ++b) {
        const double Ni = bandLevelDb_[b] - sumL;
        const double Ui = clamp(tones[b / 2], -6.0, 6.0); // flat target T_i = 0
        D[b] = Ui - Ni;
        meanD += w * D[b];
    }

    double G[kTasrNumBands];
    for (int b = 0; b < kTasrNumBands; ++b) {
        double gdb = clamp(A * (D[b] - meanD), -gmax, gmax);
        if (D[b] > kEmptyBandDb && gdb > 0.0) gdb = 0.0; // no boost when band is >24 dB under target
        G[b] = gdb;
    }

    double mapped[kTasrNumBands];
    for (int j = 0; j < kTasrNumBands; ++j) {
        double sum = 0.0;
        for (int i = 0; i < kTasrNumBands; ++i) sum += pinv_[j][i] * G[i];
        mapped[j] = clamp(sum, -kGainMaxDb, kGainMaxDb);
        if (!std::isfinite(mapped[j])) mapped[j] = 0.0;
    }

    for (int b = 0; b < kTasrNumBands; ++b) {
        const bool rising = !prevLevelValid_[b] || (bandLevelDb_[b] > prevBandLevelDb_[b] + 0.01);
        const double coeff = (silent || !rising) ? releaseCoeff_[b] : attackCoeff_[b];
        desiredGainDb_[b] = silent ? 0.0 : mapped[b];
        smoothedGainDb_[b] += coeff * (desiredGainDb_[b] - smoothedGainDb_[b]);
        if (std::abs(desiredGainDb_[b] - smoothedGainDb_[b]) < 0.0005) {
            smoothedGainDb_[b] = desiredGainDb_[b];
        }
        prevBandLevelDb_[b] = bandLevelDb_[b];
        prevLevelValid_[b] = true;
    }

    // Compute new reconstruction coefficients and linear interpolation steps.
    const double invTick = 1.0 / static_cast<double>(tickFrames_);
    for (int b = 0; b < kTasrNumBands; ++b) {
        const TasrSvfCoeffs target = tasrMakeReconCoeffs(
            filterKindForBand(b), kTasrReconHz[b], kTasrQ, smoothedGainDb_[b], sampleRate_);
        reconStep_[b].a1 = (target.a1 - reconCur_[b].a1) * invTick;
        reconStep_[b].a2 = (target.a2 - reconCur_[b].a2) * invTick;
        reconStep_[b].a3 = (target.a3 - reconCur_[b].a3) * invTick;
        reconStep_[b].k  = (target.k  - reconCur_[b].k)  * invTick;
        reconStep_[b].d  = (target.d  - reconCur_[b].d)  * invTick;
        reconStep_[b].c1 = (target.c1 - reconCur_[b].c1) * invTick;
        reconStep_[b].c2 = (target.c2 - reconCur_[b].c2) * invTick;
    }

    // Wideband trim: single slow trim, max +/-3 dB, measured against pre-TASR level.
    // Below -60 dBFS the trim returns to 0 dB so silence/fade-out noise is never boosted.
    double trimTargetDb = 0.0;
    if (!silent) {
        const double ratio = (inputTrimPower_ + 1e-12) / (outputTrimPower_ + 1e-12);
        trimTargetDb = 10.0 * std::log10(ratio);
        if (!std::isfinite(trimTargetDb)) trimTargetDb = 0.0;
        trimTargetDb = clamp(trimTargetDb, -kTrimMaxDb, kTrimMaxDb);
    }
    trimDb_ = trimTargetDb;
    const double targetLin = std::pow(10.0, trimDb_ / 20.0);
    trimLinStep_ = (targetLin - trimLinCur_) * invTick;
}

void TasrProcessor64::processBlock(double *left, double *right, int numFrames) {
    if (!left || !right || numFrames <= 0) return;
    const bool wantActive = enabled.load(std::memory_order_acquire) && amount.load(std::memory_order_relaxed) > 0.0;
    if (!wantActive && bypassMix_ <= 0.0) return; // exact pass-through, buffer untouched

    if (wantActive && !runtimeReady_) {
        resetState();
        runtimeReady_ = true;
    }

    for (int i = 0; i < numFrames; ++i) {
        if (wantActive) {
            if (bypassMix_ < 1.0) bypassMix_ = std::min(1.0, bypassMix_ + bypassStep_);
        } else {
            if (bypassMix_ > 0.0) bypassMix_ = std::max(0.0, bypassMix_ - bypassStep_);
        }

        if (tickSamplesRemaining_ <= 0) {
            updateControlTick();
            tickSamplesRemaining_ = tickFrames_;
        }
        tickSamplesRemaining_--;

        const double dryL = left[i];
        const double dryR = right[i];

        analyzeSample(dryL, dryR);

        double wetL = dryL;
        double wetR = dryR;
        for (int b = 0; b < kTasrNumBands; ++b) {
            wetL = tasrProcessSvf(wetL, reconCur_[b], reconState_[b][0]);
            wetR = tasrProcessSvf(wetR, reconCur_[b], reconState_[b][1]);
        }

        const double outPow = 0.5 * (wetL * wetL + wetR * wetR);
        outputTrimPower_ += trimPowerCoeff_ * (outPow - outputTrimPower_);
        const double inPow = 0.5 * (dryL * dryL + dryR * dryR);
        inputTrimPower_ += trimPowerCoeff_ * (inPow - inputTrimPower_);

        wetL *= trimLinCur_;
        wetR *= trimLinCur_;

        const double mix = bypassMix_;
        left[i] = dryL + mix * (wetL - dryL);
        right[i] = dryR + mix * (wetR - dryR);

        for (int b = 0; b < kTasrNumBands; ++b) {
            reconCur_[b].a1 += reconStep_[b].a1;
            reconCur_[b].a2 += reconStep_[b].a2;
            reconCur_[b].a3 += reconStep_[b].a3;
            reconCur_[b].k  += reconStep_[b].k;
            reconCur_[b].d  += reconStep_[b].d;
            reconCur_[b].c1 += reconStep_[b].c1;
            reconCur_[b].c2 += reconStep_[b].c2;
        }
        trimLinCur_ += trimLinStep_;

        if (!wantActive && bypassMix_ <= 0.0) {
            runtimeReady_ = false;
            break;
        }
    }
}

bool TasrProcessor64::isEngaged() const {
    const bool want = enabled.load(std::memory_order_acquire) && amount.load(std::memory_order_relaxed) > 0.0;
    return want || bypassMix_ > 0.0;
}

void TasrProcessor64::analyzeBlockForTest(const double *left, const double *right, int numFrames) {
    if (!left || !right || numFrames <= 0) return;
    for (int i = 0; i < numFrames; ++i) {
        analyzeSample(left[i], right[i]);
    }
}

double TasrProcessor64::bandLevelDbForTest(int band) const {
    if (band < 0 || band >= kTasrNumBands) return -120.0;
    return 10.0 * std::log10(bandEnergy_[band] + 1e-12);
}

void TasrProcessor64::mapDesiredGainsForTest(const double *G, double *outGainDb) const {
    if (!G || !outGainDb) return;
    for (int j = 0; j < kTasrNumBands; ++j) {
        double sum = 0.0;
        for (int i = 0; i < kTasrNumBands; ++i) sum += pinv_[j][i] * G[i];
        outGainDb[j] = clamp(sum, -kGainMaxDb, kGainMaxDb);
        if (!std::isfinite(outGainDb[j])) outGainDb[j] = 0.0;
    }
}

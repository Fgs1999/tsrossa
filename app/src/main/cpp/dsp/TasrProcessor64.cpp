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

TasrProcessor64::TasrProcessor64() {
    prepare(48000.0, 4096);
}

void TasrProcessor64::prepare(double sampleRate, int maxBlockFrames) {
    if (sampleRate <= 0.0) sampleRate = 48000.0;
    if (maxBlockFrames <= 0) maxBlockFrames = 4096;
    sampleRate_ = sampleRate;
    maxBlockFrames_ = maxBlockFrames;
    energyCoeff_ = 1.0 - std::exp(-1.0 / (kEnergyTauSec * sampleRate_));
    inputPowerCoeff_ = 1.0 - std::exp(-1.0 / (kInputPowerTauSec * sampleRate_));
    for (int b = 0; b < kTasrNumBands; ++b) {
        analysisCoeffs_[b] = tasrMakeAnalysisCoeffs(b, sampleRate_);
    }
    resetState();
}

void TasrProcessor64::resetState() {
    for (int b = 0; b < kTasrNumBands; ++b) {
        bandEnergy_[b] = 0.0;
        analysisState_[b][0] = TasrSvfState{};
        analysisState_[b][1] = TasrSvfState{};
    }
    totalPower_ = 0.0;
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

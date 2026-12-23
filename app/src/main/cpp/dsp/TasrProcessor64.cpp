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

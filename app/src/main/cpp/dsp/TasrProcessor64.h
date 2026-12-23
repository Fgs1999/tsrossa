#ifndef TSROSSA_TASR_PROCESSOR64_H
#define TSROSSA_TASR_PROCESSOR64_H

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

#endif // TSROSSA_TASR_PROCESSOR64_H

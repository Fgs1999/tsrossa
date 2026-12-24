#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "TasrProcessor64.h"

namespace {

constexpr double kPiD = 3.14159265358979323846;
constexpr double kSr = 48000.0;

void assertTrue(bool cond, const char *what) {
    if (!cond) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        std::exit(1);
    }
}

void assertClose(double actual, double expected, double tolerance, const char *what) {
    if (!(std::abs(actual - expected) <= tolerance)) {
        std::fprintf(stderr, "FAIL: %s (actual=%.6f expected=%.6f tol=%.6f)\n",
                     what, actual, expected, tolerance);
        std::exit(1);
    }
}

void renderAndAnalyze(TasrProcessor64 &an, const std::vector<double> &l, const std::vector<double> &r, int block) {
    for (size_t pos = 0; pos < l.size(); pos += static_cast<size_t>(block)) {
        const int n = static_cast<int>(std::min<size_t>(block, l.size() - pos));
        an.analyzeBlockForTest(l.data() + pos, r.data() + pos, n);
    }
}

void test_each_band_detects_its_center_frequency() {
    for (int band = 0; band < kTasrNumBands; ++band) {
        const double freq = kTasrBandHz[band];
        const double amp = 0.25;
        const int total = static_cast<int>(kSr * 0.8);
        std::vector<double> l(total), r(total);
        const double inc = 2.0 * kPiD * freq / kSr;
        double phase = 0.0;
        for (int i = 0; i < total; ++i) {
            const double s = amp * std::sin(phase);
            l[i] = s;
            r[i] = s;
            phase += inc;
        }
        TasrProcessor64 an;
        an.prepare(kSr, 4096);
        renderAndAnalyze(an, l, r, 256);
        const double ownDb = an.bandLevelDbForTest(band);
        for (int other = 0; other < kTasrNumBands; ++other) {
            if (other == band) continue;
            assertTrue(ownDb > an.bandLevelDbForTest(other) + 2.0,
                       "own band must dominate neighboring bands");
        }
        // Expected steady-state band power: amp^2 / 2 = 0.03125 -> -15.05 dBFS.
        assertClose(ownDb, 10.0 * std::log10(amp * amp * 0.5), 0.6,
                    "center tone level within 0.6 dB of -15.05 dBFS");
    }
    std::printf("[PASS] test_each_band_detects_its_center_frequency\n");
}

// Solves A*x = b (n x n) with partial pivoting.
std::vector<double> solveLinear(std::vector<std::vector<double>> A, std::vector<double> b) {
    const int n = static_cast<int>(b.size());
    for (int col = 0; col < n; ++col) {
        int pivot = col;
        for (int row = col + 1; row < n; ++row) {
            if (std::abs(A[row][col]) > std::abs(A[pivot][col])) pivot = row;
        }
        std::swap(A[col], A[pivot]);
        std::swap(b[col], b[pivot]);
        const double diag = A[col][col];
        if (std::abs(diag) < 1e-15) {
            std::fprintf(stderr, "FAIL: singular analysis matrix\n");
            std::exit(1);
        }
        for (int row = col + 1; row < n; ++row) {
            const double f = A[row][col] / diag;
            for (int k = col; k < n; ++k) A[row][k] -= f * A[col][k];
            b[row] -= f * b[col];
        }
    }
    std::vector<double> x(n, 0.0);
    for (int row = n - 1; row >= 0; --row) {
        double sum = b[row];
        for (int k = row + 1; k < n; ++k) sum -= A[row][k] * x[k];
        x[row] = sum / A[row][row];
    }
    return x;
}

std::vector<double> makeFlatBandMultisine(int total, double peakLimit) {
    std::vector<std::vector<double>> P(kTasrNumBands, std::vector<double>(kTasrNumBands, 0.0));
    for (int i = 0; i < kTasrNumBands; ++i) {
        for (int k = 0; k < kTasrNumBands; ++k) {
            P[i][k] = tasrAnalysisResponse(i, kTasrBandHz[k], kSr);
        }
    }
    // Solve for source tone powers so every analysis band has equal power.
    std::vector<double> ones(kTasrNumBands, 1.0);
    std::vector<double> tonePower = solveLinear(P, ones);
    std::vector<double> amp(kTasrNumBands);
    double peakSum = 0.0;
    for (int k = 0; k < kTasrNumBands; ++k) {
        if (!(tonePower[k] > 0.0)) {
            std::fprintf(stderr, "FAIL: non-positive calibrated tone power %d\n", k);
            std::exit(1);
        }
        amp[k] = std::sqrt(tonePower[k]);
        peakSum += amp[k];
    }
    const double scale = peakLimit / peakSum;

    std::vector<double> out(static_cast<size_t>(total), 0.0);
    for (int k = 0; k < kTasrNumBands; ++k) {
        const double a = amp[k] * scale;
        const double inc = 2.0 * kPiD * kTasrBandHz[k] / kSr;
        double phase = 0.0;
        for (int n = 0; n < total; ++n) {
            out[n] += a * std::sin(phase);
            phase += inc;
        }
    }
    return out;
}

void test_calibrated_multisine_gives_equal_band_levels() {
    const int total = static_cast<int>(kSr * 1.0);
    std::vector<double> sig = makeFlatBandMultisine(total, 0.5);
    TasrProcessor64 an;
    an.prepare(kSr, 4096);
    renderAndAnalyze(an, sig, sig, 256);

    double minDb = 1e9, maxDb = -1e9;
    for (int b = 0; b < kTasrNumBands; ++b) {
        const double db = an.bandLevelDbForTest(b);
        minDb = std::min(minDb, db);
        maxDb = std::max(maxDb, db);
    }
    if (maxDb - minDb >= 0.5) {
        for (int b = 0; b < kTasrNumBands; ++b) {
            std::fprintf(stderr, "  band %d (%.0f Hz): %.3f dB\n", b, kTasrBandHz[b], an.bandLevelDbForTest(b));
        }
        std::fprintf(stderr, "FAIL: flat multisine band spread %.3f dB >= 0.5 dB\n", maxDb - minDb);
        std::exit(1);
    }
    std::printf("[PASS] test_calibrated_multisine_gives_equal_band_levels (spread=%.3f dB)\n", maxDb - minDb);
}

void test_uniform_scaling_shifts_all_band_levels_equally() {
    const int total = static_cast<int>(kSr * 0.8);
    std::vector<double> l(total), r(total);
    const double inc = 2.0 * kPiD * 630.0 / kSr;
    double phase = 0.0;
    for (int i = 0; i < total; ++i) {
        const double s = 0.25 * std::sin(phase);
        l[i] = s;
        r[i] = s;
        phase += inc;
    }
    std::vector<double> l2(total), r2(total);
    for (int i = 0; i < total; ++i) {
        l2[i] = l[i] * 0.25; // -12.04 dB
        r2[i] = r[i] * 0.25;
    }
    TasrProcessor64 an1, an2;
    an1.prepare(kSr, 4096);
    an2.prepare(kSr, 4096);
    renderAndAnalyze(an1, l, r, 256);
    renderAndAnalyze(an2, l2, r2, 256);

    const double expectedShift = 20.0 * std::log10(0.25);
    for (int b = 0; b < kTasrNumBands; ++b) {
        const double d1 = an1.bandLevelDbForTest(b);
        const double d2 = an2.bandLevelDbForTest(b);
        if (d1 > -80.0) {
            assertClose(d2 - d1, expectedShift, 0.15, "uniform -12 dB shift across bands");
        }
    }
    std::printf("[PASS] test_uniform_scaling_shifts_all_band_levels_equally\n");
}

void test_silence_and_multiple_sample_rates() {
    TasrProcessor64 silent;
    silent.prepare(kSr, 4096);
    std::vector<double> zeros(4096, 0.0);
    renderAndAnalyze(silent, zeros, zeros, 256);
    for (int b = 0; b < kTasrNumBands; ++b) {
        assertClose(silent.bandLevelDbForTest(b), -120.0, 1e-9, "silence band level floor");
    }
    assertTrue(silent.totalInputPowerForTest() == 0.0, "silence input power zero");

    for (double fs : {44100.0, 96000.0}) {
        const double freq = 1600.0;
        const int total = static_cast<int>(fs * 0.5);
        std::vector<double> l(total), r(total);
        const double inc = 2.0 * kPiD * freq / fs;
        double phase = 0.0;
        for (int i = 0; i < total; ++i) {
            const double s = 0.2 * std::sin(phase);
            l[i] = s;
            r[i] = s;
            phase += inc;
        }
        TasrProcessor64 an;
        an.prepare(fs, 4096);
        renderAndAnalyze(an, l, r, 256);
        const double own = an.bandLevelDbForTest(4);
        for (int other = 0; other < kTasrNumBands; ++other) {
            if (other == 4) continue;
            assertTrue(own > an.bandLevelDbForTest(other) + 2.0,
                       "1600 Hz band dominates at 44.1k and 96k");
        }
    }
    std::printf("[PASS] test_silence_and_multiple_sample_rates\n");
}

} // namespace

int main() {
    test_each_band_detects_its_center_frequency();
    test_calibrated_multisine_gives_equal_band_levels();
    test_uniform_scaling_shifts_all_band_levels_equally();
    test_silence_and_multiple_sample_rates();
    std::printf("ALL_TASR_ANALYZER_HOST_TESTS_PASSED (4/4)\n");
    return 0;
}

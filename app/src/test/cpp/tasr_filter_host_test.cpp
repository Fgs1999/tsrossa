#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "TasrProcessor64.h"

namespace {

constexpr double kPiD = 3.14159265358979323846;

void assertClose(double actual, double expected, double tolerance, const char *what) {
    if (!(std::abs(actual - expected) <= tolerance)) {
        std::fprintf(stderr, "FAIL: %s (actual=%.6f expected=%.6f tol=%.6f)\n",
                     what, actual, expected, tolerance);
        std::exit(1);
    }
}

void test_zero_gain_is_exact_identity() {
    const double fs = 48000.0;
    uint64_t rng = 0x123456789ABCDEF0ULL;
    auto nextRand = [&]() {
        rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
        return (static_cast<int64_t>(rng >> 11) / 4503599627370496.0) * 2.0 - 1.0;
    };

    for (int kind = 0; kind <= 2; ++kind) {
        TasrSvfCoeffs c = tasrMakeReconCoeffs(kind, 1000.0, 1.0, 0.0, fs);
        TasrSvfState st;
        for (int i = 0; i < 4096; ++i) {
            const double x = nextRand();
            const double y = tasrProcessSvf(x, c, st);
            if (y != x) {
                std::fprintf(stderr, "FAIL: zero-gain identity kind=%d sample=%d x=%.17g y=%.17g\n",
                             kind, i, x, y);
                std::exit(1);
            }
        }
    }
    std::printf("[PASS] test_zero_gain_is_exact_identity\n");
}

void test_bell_center_gain_tracks_db() {
    const double fs = 48000.0;
    const double fc = 1000.0;
    const double gains[] = {-6.0, -3.0, 3.0, 6.0};
    for (double gdB : gains) {
        TasrSvfCoeffs c = tasrMakeReconCoeffs(TASR_FILTER_BELL, fc, 1.0, gdB, fs);
        const double resp = tasrReconMagnitudeDb(c, fc, fs);
        assertClose(resp, gdB, 0.02, "bell center gain");
    }
    // Bell magnitude at 0 dB is exactly 1.0.
    TasrSvfCoeffs flat = tasrMakeReconCoeffs(TASR_FILTER_BELL, fc, 1.0, 0.0, fs);
    assertClose(tasrReconMagnitudeDb(flat, fc, fs), 0.0, 1e-9, "bell 0 dB");
    std::printf("[PASS] test_bell_center_gain_tracks_db\n");
}

void test_shelf_asymptotes() {
    const double fs = 48000.0;
    // Low shelf ~70 Hz, Q=1, +6 dB: near-DC gain approaches +6 dB, high frequency approaches 0 dB.
    TasrSvfCoeffs low = tasrMakeReconCoeffs(TASR_FILTER_LOW_SHELF, 70.0, 1.0, 6.0, fs);
    const double lowDc = tasrReconMagnitudeDb(low, 10.0, fs);
    const double lowMid = tasrReconMagnitudeDb(low, 70.0, fs);
    const double lowHigh = tasrReconMagnitudeDb(low, 8000.0, fs);
    assertClose(lowDc, 6.0, 0.35, "low shelf DC");
    assertClose(lowMid, 3.0, 0.15, "low shelf at corner");
    assertClose(lowHigh, 0.0, 0.1, "low shelf high frequency");

    // High shelf ~12 kHz, Q=1, +6 dB: low frequency approaches 0 dB, high frequency approaches +6 dB.
    TasrSvfCoeffs high = tasrMakeReconCoeffs(TASR_FILTER_HIGH_SHELF, 12000.0, 1.0, 6.0, fs);
    const double highLow = tasrReconMagnitudeDb(high, 200.0, fs);
    const double highMid = tasrReconMagnitudeDb(high, 12000.0, fs);
    const double highTop = tasrReconMagnitudeDb(high, 23000.0, fs);
    assertClose(highLow, 0.0, 0.1, "high shelf low frequency");
    assertClose(highMid, 3.0, 0.15, "high shelf at corner");
    assertClose(highTop, 6.0, 0.35, "high shelf high frequency");
    std::printf("[PASS] test_shelf_asymptotes\n");
}

void test_measured_sine_matches_magnitude_helper() {
    const double fs = 48000.0;
    const double fc = 630.0;
    const double probeHz = 630.0;
    const double gainDb = 4.5;
    TasrSvfCoeffs c = tasrMakeReconCoeffs(TASR_FILTER_BELL, fc, 1.0, gainDb, fs);
    TasrSvfState st;

    const double expectedDb = tasrReconMagnitudeDb(c, probeHz, fs);
    const double amp = 0.25;
    const int settleSamples = static_cast<int>(fs * 0.25);
    const int measureSamples = 4800;
    double peakOut = 0.0;
    double phase = 0.0;
    const double inc = 2.0 * kPiD * probeHz / fs;
    for (int i = 0; i < settleSamples + measureSamples; ++i) {
        const double x = amp * std::sin(phase);
        const double y = tasrProcessSvf(x, c, st);
        if (i >= settleSamples) {
            const double ay = std::abs(y);
            if (ay > peakOut) peakOut = ay;
        }
        phase += inc;
    }
    const double measuredDb = 20.0 * std::log10(peakOut / amp);
    assertClose(measuredDb, expectedDb, 0.15, "sine response matches magnitude helper");
    std::printf("[PASS] test_measured_sine_matches_magnitude_helper\n");
}

} // namespace

int main() {
    test_zero_gain_is_exact_identity();
    test_bell_center_gain_tracks_db();
    test_shelf_asymptotes();
    test_measured_sine_matches_magnitude_helper();
    std::printf("ALL_TASR_FILTER_HOST_TESTS_PASSED (4/4)\n");
    return 0;
}

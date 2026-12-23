#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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

TasrParams activeParams(double amount = 7.0) {
    TasrParams p;
    p.enabled = true;
    p.amount = amount;
    p.gmaxDb = 3.0;
    p.attackMs = 80.0;
    p.releaseMs = 600.0;
    p.toneLowsDb = 0.0;
    p.toneLoMidsDb = 0.0;
    p.toneHiMidsDb = 0.0;
    p.toneHighsDb = 0.0;
    return p;
}

void runProcessor(TasrProcessor64 &proc, std::vector<double> &l, std::vector<double> &r, int block) {
    for (size_t pos = 0; pos < l.size(); pos += static_cast<size_t>(block)) {
        const int n = static_cast<int>(std::min<size_t>(block, l.size() - pos));
        proc.processBlock(l.data() + pos, r.data() + pos, n);
    }
}

// Builds a multisine whose tone powers are calibrated so all 8 analysis bands
// receive equal steady-state energy (flat spectral shape).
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
            std::fprintf(stderr, "FAIL: singular matrix\n");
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

std::vector<double> makeFlatBandMultisine(int total, double peakLimit, std::vector<double> *outFreqs = nullptr) {
    std::vector<std::vector<double>> P(kTasrNumBands, std::vector<double>(kTasrNumBands, 0.0));
    for (int i = 0; i < kTasrNumBands; ++i) {
        for (int k = 0; k < kTasrNumBands; ++k) {
            P[i][k] = tasrAnalysisResponse(i, kTasrBandHz[k], kSr);
        }
    }
    std::vector<double> ones(kTasrNumBands, 1.0);
    std::vector<double> tonePower = solveLinear(P, ones);
    std::vector<double> amp(kTasrNumBands);
    double peakSum = 0.0;
    for (int k = 0; k < kTasrNumBands; ++k) {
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
    if (outFreqs) *outFreqs = std::vector<double>(std::begin(kTasrBandHz), std::end(kTasrBandHz));
    return out;
}

// Acceptance 1: Amount 0 produces output identical to input, sample by sample.
void test_acceptance1_amount_zero_is_sample_exact() {
    TasrProcessor64 proc;
    proc.prepare(kSr, 4096);
    TasrParams p = activeParams(0.0);
    proc.applyParams(p);

    const int frames = 4096;
    std::vector<double> inL(frames), inR(frames), l(frames), r(frames);
    uint64_t rng = 0xCAFEBABE12345678ULL;
    for (int i = 0; i < frames; ++i) {
        rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
        inL[i] = (static_cast<int64_t>(rng >> 11) / 4503599627370496.0) * 0.8;
        rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
        inR[i] = (static_cast<int64_t>(rng >> 11) / 4503599627370496.0) * 0.8;
    }
    l = inL;
    r = inR;
    runProcessor(proc, l, r, 64);
    assertTrue(std::memcmp(l.data(), inL.data(), frames * sizeof(double)) == 0, "Amount 0 left bit-exact");
    assertTrue(std::memcmp(r.data(), inR.data(), frames * sizeof(double)) == 0, "Amount 0 right bit-exact");
    assertTrue(!proc.isEngaged(), "Amount 0 must not engage TASR");
    assertTrue(proc.bypassMixForTest() == 0.0, "Amount 0 bypass mix stays zero");

    // Also verify with tone/gmax controls set: Amount 0 still omits TASR entirely.
    p.amount = 0.0;
    p.toneLowsDb = 6.0;
    p.toneHighsDb = -6.0;
    p.gmaxDb = 6.0;
    proc.applyParams(p);
    l = inL;
    r = inR;
    runProcessor(proc, l, r, 64);
    assertTrue(std::memcmp(l.data(), inL.data(), frames * sizeof(double)) == 0, "Amount 0 with tone controls exact");
    std::printf("[PASS] test_acceptance1_amount_zero_is_sample_exact\n");
}

// Acceptance 2: with input 12 dB lower (above silence threshold), gains differ < 0.1 dB.
void test_acceptance2_level_invariance() {
    const int total = static_cast<int>(kSr * 4.0);
    std::vector<double> baseL(total), baseR(total);
    const double toneAmp[kTasrNumBands] = {0.50, 0.32, 0.16, 0.09, 0.05, 0.025, 0.012, 0.006};
    for (int b = 0; b < kTasrNumBands; ++b) {
        const double inc = 2.0 * kPiD * kTasrBandHz[b] / kSr;
        double phase = 0.0;
        for (int n = 0; n < total; ++n) {
            const double s = toneAmp[b] * std::sin(phase + b * 0.37);
            baseL[n] += s;
            baseR[n] += 0.9 * s;
            phase += inc;
        }
    }
    // Normalize peak to ~0.8.
    double peak = 0.0;
    for (int n = 0; n < total; ++n) peak = std::max(peak, std::abs(baseL[n]));
    const double norm = 0.8 / peak;
    for (int n = 0; n < total; ++n) {
        baseL[n] *= norm;
        baseR[n] *= norm;
    }
    // Lower copy: -24 dB in power = -12 dB amplitude? Spec says input 12 dB lower.
    // -12 dB amplitude = -24 dB power; gains are level-invariant either way.
    const double scale = std::pow(10.0, -12.0 / 20.0);
    std::vector<double> lowL(total), lowR(total);
    for (int n = 0; n < total; ++n) {
        lowL[n] = baseL[n] * scale;
        lowR[n] = baseR[n] * scale;
    }
    std::vector<double> l1 = baseL, r1 = baseR, l2 = lowL, r2 = lowR;

    TasrProcessor64 high, low;
    high.prepare(kSr, 4096);
    low.prepare(kSr, 4096);
    TasrParams p = activeParams(7.0);
    high.applyParams(p);
    low.applyParams(p);

    runProcessor(high, l1, r1, 128);
    runProcessor(low, l2, r2, 128);

    // Also check that corrections are actually non-trivial (test is meaningful).
    double maxGain = 0.0;
    for (int b = 0; b < kTasrNumBands; ++b) {
        maxGain = std::max(maxGain, std::abs(high.bandGainDbForTest(b)));
    }
    assertTrue(maxGain > 0.3, "spectral-shape signal must produce measurable correction");

    for (int b = 0; b < kTasrNumBands; ++b) {
        const double gh = high.bandGainDbForTest(b);
        const double gl = low.bandGainDbForTest(b);
        if (!(std::abs(gh - gl) < 0.1)) {
            std::fprintf(stderr, "FAIL: band %d gain high=%.6f low=%.6f diff=%.6f\n",
                         b, gh, gl, std::abs(gh - gl));
            std::exit(1);
        }
    }
    std::printf("[PASS] test_acceptance2_level_invariance (maxGain=%.3f dB)\n", maxGain);
}

// Acceptance 3: material equal to the flat target with tone controls at 0 -> gains near 0 dB.
void test_acceptance3_flat_material_gives_near_zero_gains() {
    const int total = static_cast<int>(kSr * 4.0);
    std::vector<double> l = makeFlatBandMultisine(total, 0.5);
    std::vector<double> r = l;

    TasrProcessor64 proc;
    proc.prepare(kSr, 4096);
    TasrParams p = activeParams(7.0);
    proc.applyParams(p);
    runProcessor(proc, l, r, 128);

    double maxAbsGain = 0.0;
    for (int b = 0; b < kTasrNumBands; ++b) {
        const double g = proc.bandGainDbForTest(b);
        maxAbsGain = std::max(maxAbsGain, std::abs(g));
        if (!(std::abs(g) < 0.75)) {
            std::fprintf(stderr, "FAIL: flat material band %d gain=%.4f dB\n", b, g);
            std::exit(1);
        }
    }
    std::printf("[PASS] test_acceptance3_flat_material_gives_near_zero_gains (max=%.3f dB)\n", maxAbsGain);
}

// Acceptance 4: silence and fade-outs do not raise noise; gains return to 0 below -60 dBFS.
void test_acceptance4_silence_and_fade_out_does_not_boost_noise() {
    // A) Loud material builds gains; then silence returns gains to 0 and output decays to zero.
    {
        const int loudFrames = static_cast<int>(kSr * 2.0);
        std::vector<double> l = makeFlatBandMultisine(loudFrames, 0.4);
        std::vector<double> r = l;
        // Make it tonal-shaped so gains become non-zero.
        for (int i = 0; i < loudFrames; ++i) {
            l[i] += 0.25 * std::sin(2.0 * kPiD * 45.0 * i / kSr);
            r[i] += 0.25 * std::sin(2.0 * kPiD * 100.0 * i / kSr);
        }
        TasrProcessor64 proc;
        proc.prepare(kSr, 4096);
        proc.applyParams(activeParams(7.0));
        runProcessor(proc, l, r, 128);
        double built = 0.0;
        for (int b = 0; b < kTasrNumBands; ++b) built = std::max(built, std::abs(proc.bandGainDbForTest(b)));
        assertTrue(built > 0.2, "loud material must build gain before silence");

        const int silentFrames = static_cast<int>(kSr * 8.0);
        std::vector<double> zl(silentFrames, 0.0), zr(silentFrames, 0.0);
        runProcessor(proc, zl, zr, 128);
        for (int b = 0; b < kTasrNumBands; ++b) {
            if (!(std::abs(proc.bandGainDbForTest(b)) < 0.12)) {
                std::fprintf(stderr, "FAIL: silence band %d gain=%.6f dB (desired=%.6f, built=%.3f)\n",
                             b, proc.bandGainDbForTest(b), proc.targetBandGainDbForTest(b), built);
                std::exit(1);
            }
        }
        double tailMax = 0.0;
        for (int i = silentFrames - 512; i < silentFrames; ++i) {
            tailMax = std::max(tailMax, std::max(std::abs(zl[i]), std::abs(zr[i])));
        }
        assertClose(tailMax, 0.0, 1e-9, "silence output decays to zero");
    }

    // B) Deep fade-out noise below -60 dBFS must not be boosted.
    {
        const int total = static_cast<int>(kSr * 6.0);
        // -80 dBFS amplitude is 1e-4; total power ~5e-9, well below 1e-6 (-60 dBFS).
        const double amp = 1.0e-4;
        std::vector<double> inL(total), inR(total);
        for (int i = 0; i < total; ++i) {
            inL[i] = amp * std::sin(2.0 * kPiD * 250.0 * i / kSr);
            inR[i] = amp * std::sin(2.0 * kPiD * 3800.0 * i / kSr);
        }
        std::vector<double> l = inL, r = inR;
        TasrProcessor64 proc;
        proc.prepare(kSr, 4096);
        proc.applyParams(activeParams(7.0));
        runProcessor(proc, l, r, 128);
        for (int b = 0; b < kTasrNumBands; ++b) {
            assertClose(proc.bandGainDbForTest(b), 0.0, 1e-9, "no gain below -60 dBFS");
        }
        double maxErr = 0.0;
        for (int i = 0; i < total; ++i) {
            maxErr = std::max(maxErr, std::max(std::abs(l[i] - inL[i]), std::abs(r[i] - inR[i])));
        }
        assertClose(maxErr, 0.0, 1e-15, "sub-threshold noise is not amplified");

        // Exponential fade-out from audible level: once below threshold the noise floor is not raised.
        std::vector<double> fl(total), fr(total);
        for (int i = 0; i < total; ++i) {
            const double envelope = 0.5 * std::exp(-static_cast<double>(i) / (kSr * 0.35));
            fl[i] = envelope * std::sin(2.0 * kPiD * 630.0 * i / kSr)
                  + 1.0e-4 * std::sin(2.0 * kPiD * 8500.0 * i / kSr);
            fr[i] = fl[i];
        }
        std::vector<double> flOut = fl, frOut = fr;
        TasrProcessor64 fade;
        fade.prepare(kSr, 4096);
        fade.applyParams(activeParams(7.0));
        runProcessor(fade, flOut, frOut, 128);
        for (int b = 0; b < kTasrNumBands; ++b) {
            if (!(std::abs(fade.bandGainDbForTest(b)) < 0.12)) {
                std::fprintf(stderr, "FAIL: fade-out band %d gain=%.6f dB\n", b, fade.bandGainDbForTest(b));
                std::exit(1);
            }
        }
        // At the end, input is dominated by the -80 dBFS floor; output must not exceed it meaningfully.
        double inRms = 0.0, outRms = 0.0;
        int count = 0;
        for (int i = total - static_cast<int>(kSr * 0.5); i < total; ++i) {
            inRms += 0.5 * (fl[i] * fl[i] + fr[i] * fr[i]);
            outRms += 0.5 * (flOut[i] * flOut[i] + frOut[i] * frOut[i]);
            ++count;
        }
        inRms = std::sqrt(inRms / count);
        outRms = std::sqrt(outRms / count);
        assertTrue(outRms <= inRms * 1.15 + 1e-9, "fade-out noise floor not boosted");
    }
    std::printf("[PASS] test_acceptance4_silence_and_fade_out_does_not_boost_noise\n");
}

void test_matrix_and_pinv_mapping() {
    TasrProcessor64 proc;
    proc.prepare(kSr, 4096);
    // Bell filters should show ~1 dB/dB at their own analysis center.
    for (int b = 1; b < kTasrNumBands - 1; ++b) {
        const double diag = proc.matrixEntryForTest(b, b);
        assertClose(diag, 1.0, 0.08, "reconstruction matrix diagonal near 1 dB/dB");
    }
    // Mapping desired band corrections through pinv must reproduce G when M*g is applied.
    double G[kTasrNumBands];
    for (int i = 0; i < kTasrNumBands; ++i) G[i] = (i % 2 == 0) ? 1.0 : -0.7;
    double g[kTasrNumBands];
    proc.mapDesiredGainsForTest(G, g);
    for (int i = 0; i < kTasrNumBands; ++i) {
        double achieved = 0.0;
        for (int j = 0; j < kTasrNumBands; ++j) achieved += proc.matrixEntryForTest(i, j) * g[j];
        assertClose(achieved, G[i], 0.08, "pinv mapping reproduces desired G");
    }
    // Clamp to +/-6 dB on extreme requests.
    double bigG[kTasrNumBands];
    for (int i = 0; i < kTasrNumBands; ++i) bigG[i] = (i < 4) ? 12.0 : -12.0;
    proc.mapDesiredGainsForTest(bigG, g);
    for (int j = 0; j < kTasrNumBands; ++j) {
        assertTrue(std::abs(g[j]) <= 6.0 + 1e-9, "filter gain clamped to +/-6 dB");
    }
    std::printf("[PASS] test_matrix_and_pinv_mapping\n");
}

void test_bypass_ramp_is_8ms_and_click_free() {
    TasrProcessor64 proc;
    proc.prepare(kSr, 4096);
    TasrParams p = activeParams(7.0);
    proc.applyParams(p);

    const double freq = 1000.0;
    const int total = static_cast<int>(kSr * 0.25);
    std::vector<double> l(total), r(total), refL(total), refR(total);
    for (int i = 0; i < total; ++i) {
        const double s = 0.5 * std::sin(2.0 * kPiD * freq * i / kSr);
        l[i] = s;
        r[i] = s;
        refL[i] = s;
        refR[i] = s;
    }

    // Enable from bypass: bypassMix must ramp 0 -> 1 over ~8 ms (384 frames at 48 kHz).
    int enableFrames = 0;
    {
        std::vector<double> bl(1), br(1);
        bl[0] = l[0];
        br[0] = r[0];
        proc.processBlock(bl.data(), br.data(), 1);
        while (proc.bypassMixForTest() < 1.0 && enableFrames < 2000) {
            bl[0] = l[enableFrames % total];
            br[0] = r[enableFrames % total];
            proc.processBlock(bl.data(), br.data(), 1);
            ++enableFrames;
        }
    }
    const int expectedRamp = static_cast<int>(std::llround(0.008 * kSr));
    assertTrue(std::abs(enableFrames + 1 - expectedRamp) <= 2, "enable ramp lasts ~8 ms");
    assertTrue(proc.isEngaged(), "TASR engaged after enable ramp");

    // Run some seconds to let corrections settle, then disable and check ramp duration.
    const int warmFrames = static_cast<int>(kSr * 1.5);
    std::vector<double> wl(warmFrames), wr(warmFrames);
    for (int i = 0; i < warmFrames; ++i) {
        const double s = 0.5 * std::sin(2.0 * kPiD * freq * i / kSr);
        wl[i] = s;
        wr[i] = s;
    }
    runProcessor(proc, wl, wr, 64);

    proc.enabled.store(false, std::memory_order_release);
    int disableFrames = 0;
    const int maxCheck = 2000;
    std::vector<double> outL(maxCheck), outR(maxCheck), inL(maxCheck), inR(maxCheck);
    for (int i = 0; i < maxCheck; ++i) {
        const double s = 0.5 * std::sin(2.0 * kPiD * freq * i / kSr);
        inL[i] = s;
        inR[i] = s;
        outL[i] = s;
        outR[i] = s;
    }
    // Process one sample at a time to observe the ramp precisely.
    for (int i = 0; i < maxCheck; ++i) {
        double a = outL[i], b = outR[i];
        proc.processBlock(&a, &b, 1);
        outL[i] = a;
        outR[i] = b;
        if (proc.isEngaged()) {
            disableFrames = i + 1;
        }
    }
    assertTrue(std::abs(disableFrames - expectedRamp) <= 2, "disable ramp lasts ~8 ms");
    assertTrue(!proc.isEngaged(), "TASR fully bypassed after ramp");
    // After the ramp, output must equal input exactly (TASR omitted).
    for (int i = disableFrames + 2; i < maxCheck; ++i) {
        assertTrue(outL[i] == inL[i] && outR[i] == inR[i], "post-ramp output is bit-exact input");
    }
    // No sample-to-sample jump larger than the smooth signal plus small ramp contribution.
    double maxJump = 0.0;
    for (int i = 1; i < maxCheck; ++i) {
        maxJump = std::max(maxJump, std::abs(outL[i] - outL[i - 1]));
    }
    const double sineSlope = 0.5 * 2.0 * kPiD * freq / kSr;
    assertTrue(maxJump < sineSlope * 1.5 + 0.02, "disable ramp has no clicks");

    // Re-verify exact identity with Amount 0 after use.
    TasrParams zero = activeParams(0.0);
    proc.resetState();
    proc.applyParams(zero);
    std::vector<double> zl = refL, zr = refR;
    runProcessor(proc, zl, zr, 64);
    assertTrue(std::memcmp(zl.data(), refL.data(), total * sizeof(double)) == 0, "Amount 0 exact after bypass");
    std::printf("[PASS] test_bypass_ramp_is_8ms_and_click_free\n");
}

} // namespace

int main() {
    test_acceptance1_amount_zero_is_sample_exact();
    test_acceptance2_level_invariance();
    test_acceptance3_flat_material_gives_near_zero_gains();
    test_acceptance4_silence_and_fade_out_does_not_boost_noise();
    test_matrix_and_pinv_mapping();
    test_bypass_ramp_is_8ms_and_click_free();
    std::printf("ALL_TASR_PROCESSOR_HOST_TESTS_PASSED (6/6)\n");
    return 0;
}

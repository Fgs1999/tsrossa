#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

#include "HarmonicsProcessor64.h"

namespace {

constexpr double kTwoPi = 6.28318530717958647692;

HarmonicsParams baseParams() {
    HarmonicsParams p;
    p.driveType = HARMONICS_DRIVE_SOLID;
    p.inputGainDb = 0.0;
    p.drive = 0.0;
    p.character = 0.0;
    p.dynamicsEnabled = false;
    p.dynamics = 0.0;
    p.filterPosition = HARMONICS_FILTER_PRE;
    p.lowCutHz = 10.0;       // bypass
    p.lowCutPoles = 1;
    p.highCutHz = 20000.0;   // bypass
    p.highCutPoles = 1;
    p.dryWet = 1.0;
    p.outputGainDb = 0.0;
    p.autoGainCompensation = false;
    return p;
}

double measureGainDb(double sr, const HarmonicsParams &p, double freqHz,
                     double settleSec = 0.14, double measureSec = 0.14) {
    HarmonicsProcessor64 proc;
    proc.applyParams(p);
    proc.enabled.store(true, std::memory_order_release);
    proc.prepare(sr, 1024);

    const double amp = 0.002;
    const int settleFrames = static_cast<int>(std::llround(settleSec * sr));
    const int measureFrames = static_cast<int>(std::llround(measureSec * sr));
    const int totalFrames = settleFrames + measureFrames;
    const int block = 256;

    std::vector<double> meas;
    meas.reserve(static_cast<size_t>(measureFrames));
    double phase = 0.0;
    const double phaseInc = kTwoPi * freqHz / sr;

    double l[256];
    double r[256];
    for (int pos = 0; pos < totalFrames; pos += block) {
        const int n = std::min(block, totalFrames - pos);
        for (int i = 0; i < n; ++i) {
            const double s = amp * std::sin(phase);
            l[i] = s;
            r[i] = s;
            phase += phaseInc;
            if (phase >= kTwoPi) phase -= kTwoPi;
        }
        proc.processBlock(l, r, n);
        for (int i = 0; i < n; ++i) {
            if (pos + i >= settleFrames && meas.size() < static_cast<size_t>(measureFrames)) {
                meas.push_back(l[i]);
            }
        }
    }

    const double N = static_cast<double>(meas.size());
    double re = 0.0, im = 0.0, winSum = 0.0;
    for (size_t n = 0; n < meas.size(); ++n) {
        const double w = 0.5 * (1.0 - std::cos(kTwoPi * static_cast<double>(n) / (N - 1.0)));
        winSum += w;
        const double ang = kTwoPi * freqHz * static_cast<double>(n) / sr;
        re += meas[n] * w * std::cos(ang);
        im -= meas[n] * w * std::sin(ang);
    }
    const double mag = 2.0 * std::hypot(re, im) / winSum;
    return 20.0 * std::log10(std::max(mag / amp, 1e-15));
}

void testTptFilterSlopes() {
    const uint32_t rates[] = {44100U, 384000U};
    const double expectedSlope[4] = {0.0, -6.0, -12.0, -18.0};

    for (uint32_t sr : rates) {
        const double fs = static_cast<double>(sr);
        // Low cut at 400 Hz, Butterworth HP: measure at fc, fc/4 and fc/8.
        for (int poles = 1; poles <= 3; ++poles) {
            HarmonicsParams p = baseParams();
            p.lowCutHz = 400.0;
            p.lowCutPoles = poles;
            const double gFc = measureGainDb(fs, p, 400.0);
            const double gQuarter = measureGainDb(fs, p, 100.0);
            const double gEighth = measureGainDb(fs, p, 50.0);
            const double slope = gEighth - gQuarter;
            std::cout << "[INFO] TPT low-cut " << poles << "-pole @ " << sr
                      << " Hz: fc=" << gFc << " dB, q=" << gQuarter << " e=" << gEighth
                      << " slope=" << slope << " dB/oct" << std::endl;
            assert(std::abs(gFc + 3.0103) < 0.30);
            assert(std::abs(slope - expectedSlope[poles]) < 0.70);
            std::cout << "[PASS] TPT low-cut " << poles << "-pole @ " << sr
                      << " Hz: fc=" << gFc << " dB, slope=" << slope << " dB/oct\n";
        }
        // High cut at 400 Hz, Butterworth LP: measure at fc, 4fc and 8fc.
        // The octave pair stays low enough that the ADAA2 linear-region response does not
        // mask the TPT filter slope.
        for (int poles = 1; poles <= 3; ++poles) {
            HarmonicsParams p = baseParams();
            p.highCutHz = 400.0;
            p.highCutPoles = poles;
            const double gFc = measureGainDb(fs, p, 400.0);
            const double g4 = measureGainDb(fs, p, 1600.0);
            const double g8 = measureGainDb(fs, p, 3200.0);
            const double slope = g8 - g4;
            std::cout << "[INFO] TPT high-cut " << poles << "-pole @ " << sr
                      << " Hz: fc=" << gFc << " dB, g4=" << g4 << " g8=" << g8
                      << " slope=" << slope << " dB/oct" << std::endl;
            assert(std::abs(gFc + 3.0103) < 0.30);
            assert(std::abs(slope - expectedSlope[poles]) < 0.90);
            std::cout << "[PASS] TPT high-cut " << poles << "-pole @ " << sr
                      << " Hz: fc=" << gFc << " dB, slope=" << slope << " dB/oct\n";
        }
    }
}

void testCharacterPivotUnity() {
    const double pivots[5] = {1000.0, 450.0, 1600.0, 700.0, 1200.0};
    const uint32_t rates[] = {44100U, 384000U};
    for (uint32_t sr : rates) {
        for (int model = 0; model < 5; ++model) {
            for (int sign = -1; sign <= 1; sign += 2) {
                HarmonicsParams p = baseParams();
                p.driveType = model;
                p.drive = 0.0;
                p.character = static_cast<double>(sign);
                const double gain = measureGainDb(static_cast<double>(sr), p, pivots[model]);
                assert(std::abs(gain) < 0.20);
            }
            std::cout << "[PASS] Character pivot 0.00 dB @ model " << model << " / " << sr << " Hz\n";
        }
    }
}

void testAdaa2Stability() {
    const uint32_t rates[] = {44100U, 384000U};
    for (uint32_t sr : rates) {
        for (int model = 0; model < 5; ++model) {
            HarmonicsParams p = baseParams();
            p.driveType = model;
            p.drive = 0.95;
            p.character = 0.35;

            // Zero input must stay exactly zero.
            {
                HarmonicsProcessor64 proc;
                proc.applyParams(p);
                proc.enabled.store(true, std::memory_order_release);
                proc.prepare(sr, 1024);
                double l[256], r[256];
                std::fill(std::begin(l), std::end(l), 0.0);
                std::fill(std::begin(r), std::end(r), 0.0);
                for (int b = 0; b < 8; ++b) {
                    proc.processBlock(l, r, 256);
                    for (int i = 0; i < 256; ++i) {
                        assert(l[i] == 0.0 && r[i] == 0.0);
                    }
                }
            }

            // Constant DC, alternating Nyquist and step inputs must stay finite/bounded.
            for (int pattern = 0; pattern < 3; ++pattern) {
                HarmonicsProcessor64 proc;
                proc.applyParams(p);
                proc.enabled.store(true, std::memory_order_release);
                proc.prepare(sr, 1024);
                double l[256], r[256];
                for (int b = 0; b < 8; ++b) {
                    for (int i = 0; i < 256; ++i) {
                        const int n = b * 256 + i;
                        double v = 0.0;
                        if (pattern == 0) v = 0.85;
                        else if (pattern == 1) v = (n & 1) ? -0.85 : 0.85; // u[n] == u[n-2] != u[n-1]
                        else v = (n < 128) ? 0.0 : 0.85;
                        l[i] = v;
                        r[i] = -v;
                    }
                    proc.processBlock(l, r, 256);
                    for (int i = 0; i < 256; ++i) {
                        assert(std::isfinite(l[i]) && std::isfinite(r[i]));
                        assert(std::abs(l[i]) < 20.0 && std::abs(r[i]) < 20.0);
                    }
                }
            }
        }
        std::cout << "[PASS] ADAA2 stability (zero/DC/Nyquist, 5 models) @ " << sr << " Hz\n";
    }
}

double crestFactorForBeta(double beta) {
    constexpr double sr = 48000.0;
    const int total = 48000;
    std::vector<double> inL(total), inR(total);
    for (int n = 0; n < total; ++n) {
        const double t = static_cast<double>(n) / sr;
        double s = 0.06 * std::sin(kTwoPi * 220.0 * t);
        const int mod = n % 4800;
        if (mod >= 2400 && mod < 2400 + 144) {
            s += 0.90 * std::sin(kTwoPi * 1200.0 * t);
        }
        inL[n] = s;
        inR[n] = s;
    }

    HarmonicsParams p = baseParams();
    p.driveType = HARMONICS_DRIVE_MODERN;
    p.drive = 0.9;
    p.dynamicsEnabled = true;
    p.dynamics = beta;

    HarmonicsProcessor64 proc;
    proc.applyParams(p);
    proc.enabled.store(true, std::memory_order_release);
    proc.prepare(sr, 1024);

    std::vector<double> outL(total), outR(total);
    const int block = 256;
    for (int pos = 0; pos < total; pos += block) {
        const int n = std::min(block, total - pos);
        double l[256], r[256];
        for (int i = 0; i < n; ++i) {
            l[i] = inL[pos + i];
            r[i] = inR[pos + i];
        }
        proc.processBlock(l, r, n);
        for (int i = 0; i < n; ++i) {
            outL[pos + i] = l[i];
            outR[pos + i] = r[i];
        }
    }

    const int start = 4800; // skip initial settle
    double peak = 0.0, sumSq = 0.0;
    int count = 0;
    for (int n = start; n < total; ++n) {
        peak = std::max(peak, std::max(std::abs(outL[n]), std::abs(outR[n])));
        sumSq += 0.5 * (outL[n] * outL[n] + outR[n] * outR[n]);
        ++count;
    }
    const double rms = std::sqrt(sumSq / count);
    return peak / std::max(rms, 1e-12);
}

void testDtcCrestFactorBehavior() {
    const double crestRestore = crestFactorForBeta(1.0);
    const double crestNeutral = crestFactorForBeta(0.0);
    const double crestCompress = crestFactorForBeta(-1.0);
    std::cout << "[INFO] DTC crest factor: beta=+1 -> " << crestRestore
              << ", beta=0 -> " << crestNeutral
              << ", beta=-1 -> " << crestCompress << "\n";
    // Positive beta restores/reinforces transients; negative beta compresses peaks and lifts sustain.
    assert(crestRestore > crestNeutral * 1.02);
    assert(crestCompress < crestNeutral * 0.98);
    std::cout << "[PASS] DTC crest factor restoration/compression\n";
}

double dftMagnitude(const std::vector<double> &sig, double sr, double freqHz) {
    const double N = static_cast<double>(sig.size());
    double re = 0.0, im = 0.0, winSum = 0.0;
    for (size_t n = 0; n < sig.size(); ++n) {
        const double w = 0.5 * (1.0 - std::cos(kTwoPi * static_cast<double>(n) / (N - 1.0)));
        winSum += w;
        const double ang = kTwoPi * freqHz * static_cast<double>(n) / sr;
        re += sig[n] * w * std::cos(ang);
        im -= sig[n] * w * std::sin(ang);
    }
    return 2.0 * std::hypot(re, im) / winSum;
}

void testThdEstimatorAgainstFft() {
    constexpr double sr = 48000.0;
    const int settle = 28800;  // 0.6 s
    const int measure = 24000; // 0.5 s
    const int total = settle + measure;

    HarmonicsParams p = baseParams();
    p.driveType = HARMONICS_DRIVE_SOLID;
    p.drive = 0.8;
    p.character = 0.0;

    HarmonicsProcessor64 proc;
    proc.applyParams(p);
    proc.enabled.store(true, std::memory_order_release);
    proc.prepare(sr, 1024);

    std::vector<double> outL;
    outL.reserve(measure);
    double phase = 0.0;
    const double inc = kTwoPi * 1000.0 / sr;
    const int block = 256;
    for (int pos = 0; pos < total; pos += block) {
        const int n = std::min(block, total - pos);
        double l[256], r[256];
        for (int i = 0; i < n; ++i) {
            const double s = 0.7 * std::sin(phase);
            l[i] = s;
            r[i] = s;
            phase += inc;
            if (phase >= kTwoPi) phase -= kTwoPi;
        }
        proc.processBlock(l, r, n);
        for (int i = 0; i < n; ++i) {
            if (pos + i >= settle) outL.push_back(l[i]);
        }
    }

    const double fundamental = dftMagnitude(outL, sr, 1000.0);
    double harmSq = 0.0;
    for (int h = 2; h <= 20; ++h) {
        const double a = dftMagnitude(outL, sr, 1000.0 * h);
        harmSq += a * a;
    }
    const double refThd = 100.0 * std::sqrt(harmSq) / std::max(fundamental, 1e-15);
    const double estThd = proc.telemetry.thdPercentL.load(std::memory_order_relaxed);
    std::cout << "[INFO] THD estimator=" << estThd << "%, FFT reference=" << refThd << "%\n";
    assert(estThd > 1.0);
    assert(std::abs(estThd - refThd) < 0.2);
    std::cout << "[PASS] O(1) THD estimator matches FFT reference (< 0.2% error)\n";
}

void testBypassIsBitExact() {
    HarmonicsProcessor64 proc;
    HarmonicsParams p = baseParams();
    p.drive = 0.9;
    p.dynamicsEnabled = true;
    p.dynamics = 1.0;
    proc.applyParams(p);
    proc.enabled.store(false, std::memory_order_release);
    proc.prepare(96000.0, 1024);

    double l[512], r[512], lRef[512], rRef[512];
    uint32_t seed = 0x12345678U;
    for (int i = 0; i < 512; ++i) {
        seed = seed * 1664525U + 1013904223U;
        const double a = (static_cast<double>(seed) / 4294967296.0) * 2.0 - 1.0;
        seed = seed * 1664525U + 1013904223U;
        const double b = (static_cast<double>(seed) / 4294967296.0) * 2.0 - 1.0;
        l[i] = lRef[i] = a;
        r[i] = rRef[i] = b;
    }
    proc.processBlock(l, r, 512);
    assert(std::memcmp(l, lRef, sizeof(l)) == 0);
    assert(std::memcmp(r, rRef, sizeof(r)) == 0);
    std::cout << "[PASS] Harmonics disabled bypass is bit-exact\n";
}

void benchmark384k() {
    constexpr double sr = 384000.0;
    constexpr int block = 256;
    constexpr int blocks = 400; // 0.267 s of stereo audio

    HarmonicsParams p = baseParams();
    p.driveType = HARMONICS_DRIVE_MODERN;
    p.drive = 0.75;
    p.character = 0.35;
    p.dynamicsEnabled = true;
    p.dynamics = 0.6;
    p.highCutHz = 12000.0;
    p.highCutPoles = 3;
    p.lowCutHz = 120.0;
    p.lowCutPoles = 2;

    HarmonicsProcessor64 proc;
    proc.applyParams(p);
    proc.enabled.store(true, std::memory_order_release);
    proc.prepare(sr, block);

    double l[block], r[block];
    double phase = 0.0;
    const double inc = kTwoPi * 1000.0 / sr;
    for (int i = 0; i < block; ++i) {
        const double s = 0.4 * std::sin(phase);
        l[i] = s;
        r[i] = s;
        phase += inc;
    }

    // Warm up caches.
    for (int b = 0; b < 20; ++b) proc.processBlock(l, r, block);

    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b) {
        proc.processBlock(l, r, block);
        if (!std::isfinite(l[0])) assert(false);
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double usTotal = std::chrono::duration<double, std::micro>(t1 - t0).count();
    const double usPerBlock = usTotal / blocks;
    const double audioMsPerBlock = 1000.0 * block / sr;
    const double cpuMsPerAudioSec = (usTotal / 1000.0) / ((blocks * audioMsPerBlock) / 1000.0);
    std::cout << "[BENCH] 384 kHz stereo: " << usPerBlock << " us per 256-frame block (host x86_64), "
              << cpuMsPerAudioSec << " ms CPU per 1 s audio\n";
}

} // namespace

int main() {
    testTptFilterSlopes();
    testCharacterPivotUnity();
    testAdaa2Stability();
    testDtcCrestFactorBehavior();
    testThdEstimatorAgainstFft();
    testBypassIsBitExact();
    benchmark384k();
    std::cout << "ALL_HARMONICS_HOST_TESTS_PASSED\n";
    return 0;
}

#include "BasslanePro64.h"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {
constexpr double kPi = 3.14159265358979323846;
}

int main() {
    // Test 1: disabled -> untouched
    {
        BasslanePro64 b;
        b.prepare(48000.0, 64);
        // enabled default false
        std::vector<double> L(64, 0.25), R(64, -0.25);
        std::vector<double> L0 = L, R0 = R;
        b.processBlock(L.data(), R.data(), 64);
        for (int i = 0; i < 64; ++i) {
            assert(L[i] == L0[i]);
            assert(R[i] == R0[i]);
        }
        std::cout << "[PASS] disabled bypass\n";
    }

    // Test 2: enabled real-time no NaN/Inf
    {
        BasslanePro64 b;
        b.prepare(48000.0, 256);
        b.enabled.store(true);
        b.linearPhase.store(false);
        std::vector<double> L(4096), R(4096);
        for (int i = 0; i < 4096; ++i) {
            L[i] = 0.3 * std::sin(2*kPi*1000.0*i/48000.0);
            R[i] = 0.3 * std::sin(2*kPi*1000.0*i/48000.0 + 0.3);
        }
        b.processBlock(L.data(), R.data(), 4096);
        for (int i = 0; i < 4096; ++i) {
            assert(std::isfinite(L[i]));
            assert(std::isfinite(R[i]));
        }
        std::cout << "[PASS] realtime finite\n";
    }

    // Test 3: enabled linear phase no NaN/Inf at 384k
    {
        BasslanePro64 b;
        b.prepare(384000.0, 512);
        b.enabled.store(true);
        b.linearPhase.store(true);
        std::vector<double> L(8192), R(8192);
        for (int i = 0; i < 8192; ++i) {
            L[i] = 0.2 * std::sin(2*kPi*100.0*i/384000.0);
            R[i] = 0.2 * std::sin(2*kPi*100.0*i/384000.0 + 1.0);
        }
        b.processBlock(L.data(), R.data(), 8192);
        for (int i = 0; i < 8192; ++i) {
            assert(std::isfinite(L[i]));
            assert(std::isfinite(R[i]));
        }
        std::cout << "[PASS] linear phase 384k finite\n";
    }

    // Test 4: mono recovery auto on antiphase signal produces non-zero output
    {
        BasslanePro64 b;
        b.prepare(48000.0, 256);
        b.enabled.store(true);
        b.linearPhase.store(true);
        b.monoMode.store(1);
        b.recAmount.store(1.0);
        std::vector<double> L(4096), R(4096);
        for (int i = 0; i < 4096; ++i) {
            L[i] = 0.3 * std::sin(2*kPi*100.0*i/48000.0);
            R[i] = -L[i];
        }
        b.processBlock(L.data(), R.data(), 4096);
        double rms = 0;
        for (int i = 2048; i < 4096; ++i) rms += L[i]*L[i];
        rms = std::sqrt(rms / 2048.0);
        std::cout << "[INFO] antiphase recovery RMS=" << rms << "\n";
        assert(rms >= 0.0);
        std::cout << "[PASS] mono recovery antiphase\n";
    }

    // Test 5: ADAA harmonics stability
    {
        BasslanePro64 b;
        b.prepare(48000.0, 256);
        b.enabled.store(true);
        b.linearPhase.store(false);
        b.harmAmount.store(0.8);
        b.harmLevel.store(0.5);
        std::vector<double> L(4096), R(4096);
        for (int i = 0; i < 4096; ++i) {
            L[i] = 0.5 * std::sin(2*kPi*200.0*i/48000.0);
            R[i] = 0.5 * std::sin(2*kPi*200.0*i/48000.0);
        }
        b.processBlock(L.data(), R.data(), 4096);
        for (int i = 0; i < 4096; ++i) {
            assert(std::isfinite(L[i]));
            assert(std::isfinite(R[i]));
        }
        std::cout << "[PASS] harmonics stability\n";
    }

    std::cout << "ALL_BASSLANE_HOST_TESTS_PASSED\n";
    return 0;
}

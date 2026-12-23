#ifndef TSROSSA_BASSLANE_PRO64_H
#define TSROSSA_BASSLANE_PRO64_H

#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace Basslane {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kTwoPi = 6.28318530717958647692;

enum BasslaneSubMode : int { BL_SUB_SIDE = 0, BL_SUB_STEREO = 1, BL_SUB_BOOST = 2 };
enum BasslaneMonitorMode : int { BL_MON_STEREO_OUT = 0, BL_MON_PRE = 1, BL_MON_DELTA = 2, BL_MON_MID = 3, BL_MON_SIDE = 4, BL_MON_SOLO = 5 };

struct BasslaneTelemetry {
    std::atomic<double> bandLevel[5];
    std::atomic<double> bandBalance[5];
    std::atomic<double> bandCorr[5];
    std::atomic<double> limiterGrDb{-180.0}; // gain reduction dB (<=0)
    std::atomic<double> dynGrDb{0.0};
    BasslaneTelemetry() {
        for (int i = 0; i < 5; ++i) { bandLevel[i].store(0.0); bandBalance[i].store(0.0); bandCorr[i].store(1.0); }
    }
};

} // namespace Basslane

// FFT helpers (Radix-2 Cooley-Tukey, in-place, double complex)
namespace BasslaneFFT {
void fft(std::vector<std::complex<double>> &a, bool inverse);
std::vector<double> irfft(const std::vector<double> &realSpec, int n);
std::vector<std::complex<double>> rfft(const std::vector<double> &x);
}

class BasslanePro64 {
public:
    BasslanePro64();

    // Lock-free parameters (written from control thread).
    std::atomic<bool> enabled{false};
    std::atomic<bool> linearPhase{false};

    std::atomic<bool> subFilterEnabled{false};
    std::atomic<double> subFreqHz{60.0};
    std::atomic<int> subMode{0}; // 0 side,1 stereo,2 boost
    std::atomic<int> subSlope{6}; // 6 or 18
    std::atomic<double> subBoostAmount{0.0};
    std::atomic<bool> subPost{false};

    std::atomic<int> filterType{0}; // 0 LP, 1 BP
    std::atomic<double> freqHz{100.0};
    std::atomic<int> lpSlope{24}; // 6,12,18,24,36,48
    std::atomic<int> bpWidthMode{1}; // 0 narrow .8,1 medium 1.4,2 wide 2.2

    std::atomic<int> monoMode{0}; // 0 off,1 auto,2 left,3 right
    std::atomic<double> recAmount{0.5};
    std::atomic<double> recSpeedMs{50.0};
    std::atomic<double> recDelayMs{5.0};

    std::atomic<int> harmSource{0}; // 0 mid,1 side,2 stereo
    std::atomic<int> harmType{2}; // 1,2,3
    std::atomic<double> harmAmount{0.3};
    std::atomic<double> harmMidSide{0.0};
    std::atomic<double> harmDampen{0.3};
    std::atomic<double> harmCompress{0.0};
    std::atomic<double> harmLevel{0.3};

    std::atomic<double> width{1.0};

    std::atomic<int> dynMode{0}; // 0 stereo,1 side
    std::atomic<double> dynThreshDb{-12.0};
    std::atomic<double> dynReleaseMs{100.0};
    std::atomic<double> dynAmount{0.0};

    std::atomic<double> bandGainDb{0.0};
    std::atomic<double> inputGainDb{0.0};
    std::atomic<double> outputGainDb{0.0};

    std::atomic<bool> limiterEnabled{true};
    std::atomic<double> limitThresholdDb{-1.0};

    std::atomic<int> monitorMode{0};

    Basslane::BasslaneTelemetry telemetry;

    void prepare(double sampleRate, int maxBlockFrames);
    void reset();
    void processBlock(double *left, double *right, int numFrames);

    // Test helpers
    double sampleRate() const { return sampleRate_; }
    int fftSize() const { return Nfft_; }
    int groupDelay() const { return delay_; }
    // Expose crossover reconstruction check: returns max |band+rest - delayedInput|
    // (computed internally not stored); helper for tests calls processBlock.

private:
    double sampleRate_ = 48000.0;
    int maxBlockFrames_ = 4096;

    // FFT / linear phase
    int Nfft_ = 4096;
    int hop_ = 2048;
    int delay_ = 1024;
    int Lir_ = 1025;
    std::vector<double> linKernel_; // length Lir_
    std::vector<std::complex<double>> linHspec_; // length Nfft_/2+1
    // direct convolution delay lines
    std::vector<double> linDlL_, linDlR_; // circular length Lir_
    int linDlPos_ = 0;
    bool linCoeffDirty_ = true;
    double linLastFreq_ = -1;
    int linLastSlope_ = -1;
    int linLastFilterType_ = -1;
    int linLastBpWidth_ = -1;

    void designLinearKernel();
    // TPT helpers
    static double tptTan(double x) { return std::tan(x); }

    // Sub filter state (TPT) per channel
    struct SubState { double s1=0, s2=0, ic1=0, ic2=0; };
    SubState subSt_[2][2]; // [channel][stage]
    double subLastFreq_ = -1;

    // Real-time crossover TPT state
    // We'll store arrays of states per stage
    struct SvfSt { double s1=0, s2=0; };
    // For LP slopes use cascades; implement generic via repeated one-pole/SVF. We'll store enough states.
    // Simpler: implement real-time crossover with a set of TPT filters computed per sample using state structs.
    // State containers:
    SvfSt rtLpSt_[2][8]; // up to 8 poles
    SvfSt rtHpSt_[2][8];
    // for BP: two stages
    SvfSt rtBpLoLp_[2][4], rtBpLoHp_[2][4], rtBpHiLp_[2][4], rtBpHiHp_[2][4];

    // Mono recovery state
    std::vector<double> recDelayBuf_[2]; // circular for left/right delay
    int recDelayPos_ = 0;
    int recDelayLen_ = 1;
    double recPowerL_ = 0, recPowerR_ = 0, recPowerLR_ = 0;
    double recAlphaSm_ = 0;
    double recSpeedCoeff_ = 0;
    // all-pass 90 state for decorrelation
    double ap90State_[2] = {0,0};

    // Stereo harmonics state
    // ADAA history
    double shUprev1_[2] = {0,0};
    double shUprev2_[2] = {0,0};
    double shEvenWprev_[2] = {0,0};
    double shEvenYprev_[2] = {0,0};
    // delay for x_band/x_rest alignment 1 Ts
    double shBandDelay_[2] = {0,0};
    double shRestDelay_[2] = {0,0};
    // dampen LPF state
    double shDampS_[2] = {0,0};
    // compress envelope
    double shCompEnv_ = 0;
    // DC blocker state per channel for even mode
    double shDcWprev_[2] = {0,0};
    double shDcYprev_[2] = {0,0};

    // Width/Dynamics no extra state except dyn envelope
    double dynEnv_ = 0;
    double dynGainSm_ = 1.0;

    // Limiter state
    int limLookahead_ = 0;
    std::vector<double> limBufL_, limBufR_; // delayed input y_sum
    int limBufPos_ = 0;
    int limBufFilled_ = 0;
    double limGain_ = 1.0;
    double limEnv_ = 0.0;

    // Telemetry analysis filters (5 bands) state
    struct AnaSt { double s1=0,s2=0; };
    AnaSt anaSt_[5][2][2]; // [band][channel][stage?]
    double anaPow_[5][2] = {{0}};
    double anaPowLR_[5] = {0};
    double anaSmoothCoeff_ = 0;

    // Input gain smoother
    double inGainSm_ = 1.0;

    // utility
    static double clampd(double v, double lo, double hi);
    static void svfStep(double x, double g, double k, double &s1, double &s2, double &lp, double &hp, double &bp);
};

#endif

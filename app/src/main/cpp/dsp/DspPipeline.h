#ifndef TSROSSA_DSP_PIPELINE_H
#define TSROSSA_DSP_PIPELINE_H

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "ParametricEq.h"
#include "DynamicsCompressor.h"
#include "HypeProcessor64.h"
#include "HarmonicsProcessor64.h"
#include "TasrProcessor64.h"
#include "BasslanePro64.h"
#include "StereoLinkedPeakLimiter.h"
#include "TpdfDither.h"
#include "PcmPacker.h"

/**
 * Pure C++17 Static Value-Composed Audio DSP Engine (shared-ready: Android & macOS CoreAudio).
 * Zero heap allocation and zero locks on the real-time USB audio callback path.
 */
class DspPipeline {
public:
    static constexpr double kCrossfadeDurationSec = 0.008;
    static constexpr uint32_t kSilenceGateFrames = 64U;

    void resetRuntimeState(uint32_t sampleRate) {
        const uint32_t sr = sampleRate > 0 ? sampleRate : 48000U;
        limiter.reset(sr);
        compressor.reset(sr);
        hypeProcessor.prepare(sr, 4096);
        harmonicsProcessor.prepare(sr, 4096);
        tasrProcessor.prepare(static_cast<double>(sr), 4096);
        basslaneProcessor.prepare(static_cast<double>(sr), 4096);
        consecutiveSilentFrames = 0;
        wetMix = 0.0;
        limiterPrefillRemaining = 0;
        prevAnyModuleActive = false;
        prevCompEffective = false;
    }

    HypeProcessor64 hypeProcessor;
    HarmonicsProcessor64 harmonicsProcessor;
    TasrProcessor64 tasrProcessor;
    BasslanePro64 basslaneProcessor;

    double getWetMixForTest() const { return wetMix; }
    int getLimiterPrefillRemainingForTest() const { return limiterPrefillRemaining; }
    bool isCompressorBypassRampingForTest() const { return compressor.isBypassRamping(); }
    int getLimiterLookaheadFrames() const { return limiter.getLookaheadFrames(); }

    void processBlock(
        const DspProcessParams &params,
        const PeqCoeffBank &peqBank,
        BiquadState (&peqFilterStates)[kMaxPeqChannels][kNumPeqBands],
        const CompressorCoeffBank &compBank,
        DspProcessResult &outResult
    ) {
        const uint32_t activeSr = (params.sampleRate > 0U) ? params.sampleRate : 48000U;
        const size_t numSamples = params.frames * static_cast<size_t>(params.channels);
        const bool peqEffective = params.peqEnabled && peqBank.hasActiveFilter;
        const bool compEffective = params.compEnabled && compBank.hasActiveProcessing;
        const bool hypeEffective = params.hypeEnabled && hypeProcessor.enabled.load(std::memory_order_relaxed);
        const bool harmonicsEffective = params.harmonicsEnabled && harmonicsProcessor.enabled.load(std::memory_order_relaxed);
        const bool tasrEffective = params.tasrEnabled && tasrProcessor.isEngaged();
        const bool basslaneEffective = params.basslaneEnabled && basslaneProcessor.enabled.load(std::memory_order_relaxed);
        const bool anyModuleActive = peqEffective || compEffective || hypeEffective || harmonicsEffective || tasrEffective || basslaneEffective;

        if (params.forceStateReset) {
            for (int ch = 0; ch < kMaxPeqChannels; ++ch) {
                for (int b = 0; b < kNumPeqBands; ++b) {
                    peqFilterStates[ch][b].reset();
                }
            }
            compressor.reset(activeSr);
            limiter.reset(activeSr);
            hypeProcessor.prepare(activeSr, 4096);
            harmonicsProcessor.prepare(activeSr, 4096);
            tasrProcessor.prepare(static_cast<double>(activeSr), 4096);
            basslaneProcessor.prepare(static_cast<double>(activeSr), 4096);
            consecutiveSilentFrames = 0;
            limiterPrefillRemaining = 0;
            wetMix = anyModuleActive ? 1.0 : 0.0;
            prevAnyModuleActive = anyModuleActive;
            prevCompEffective = compEffective;
        } else {
            limiter.ensureSampleRate(activeSr);
            if (params.peqForceStateReset) {
                for (int ch = 0; ch < kMaxPeqChannels; ++ch) {
                    for (int b = 0; b < kNumPeqBands; ++b) {
                        peqFilterStates[ch][b].reset();
                    }
                }
            }

            const bool resumingCompMidRamp = compEffective && compressor.isBypassRamping();
            if (compEffective) {
                if (resumingCompMidRamp) {
                    compressor.cancelBypassRamp();
                } else if (params.compForceStateReset) {
                    compressor.reset(activeSr);
                }
            } else {
                if (prevCompEffective) {
                    compressor.beginBypassRamp(activeSr);
                } else if (params.compForceStateReset && !compressor.isBypassRamping()) {
                    compressor.reset(activeSr);
                }
            }

            if (anyModuleActive && !prevAnyModuleActive) {
                if (wetMix <= 0.0001) {
                    for (int ch = 0; ch < kMaxPeqChannels; ++ch) {
                        for (int b = 0; b < kNumPeqBands; ++b) {
                            peqFilterStates[ch][b].reset();
                        }
                    }
                    if (!resumingCompMidRamp) {
                        compressor.reset(activeSr);
                    }
                    limiter.reset(activeSr);
                    hypeProcessor.prepare(activeSr, 4096);
                    harmonicsProcessor.prepare(activeSr, 4096);
                    tasrProcessor.prepare(static_cast<double>(activeSr), 4096);
                    basslaneProcessor.prepare(static_cast<double>(activeSr), 4096);
                    limiterPrefillRemaining = limiter.getLookaheadFrames();
                    wetMix = 0.0;
                }
            }
            prevAnyModuleActive = anyModuleActive;
            prevCompEffective = compEffective;
        }

        const bool compRampActive = !compEffective && compressor.isBypassRamping();
        const bool crossfadeActive = (!anyModuleActive && (wetMix > 0.0 || limiterPrefillRemaining > 0));

        double curVol = params.currentVolume;
        const double tgtVol = params.targetVolume;
        const double maxStepPerFrame = 1.0 / std::max(64.0, static_cast<double>(activeSr) * 0.015);
        double volDelta = 0.0;
        if (std::abs(tgtVol - curVol) > 0.00005) {
            volDelta = (tgtVol > curVol) ? maxStepPerFrame : -maxStepPerFrame;
        } else {
            curVol = tgtVol;
        }

        if (!anyModuleActive && !crossfadeActive && !compRampActive &&
            curVol >= 0.9999 && tgtVol >= 0.9999 && volDelta == 0.0) {
            outResult.finalVolume = 1.0;
            outResult.bitPerfectDirectPass = true;
            outResult.compressorGainDb = 0.0f;
            outResult.limiterGainReductionDb = 0.0f;
            outResult.peqEffective = false;
            outResult.compEffective = false;
            outResult.hypeEffective = false;
            outResult.harmonicsEffective = false;
            outResult.tasrEffective = false;
            outResult.basslaneEffective = false;
            PcmPacker::packBitPerfectInteger(params, numSamples);
            return;
        }

        outResult.bitPerfectDirectPass = false;
        outResult.compressorGainDb = 0.0f;
        outResult.limiterGainReductionDb = 0.0f;
        outResult.peqEffective = peqEffective;
        outResult.compEffective = compEffective;
        outResult.hypeEffective = hypeEffective;
        outResult.harmonicsEffective = harmonicsEffective;
        outResult.tasrEffective = tasrEffective;
        outResult.basslaneEffective = basslaneEffective;

        const uint32_t chCount = std::min<uint32_t>(params.channels, static_cast<uint32_t>(kMaxPeqChannels));
        const bool need24QuantIn32 = (params.subframeSize == 4 && params.bitResolution == 24);
        const bool limiterEnabled = anyModuleActive || crossfadeActive || compRampActive;
        const double crossfadeStep = 1.0 / std::max(64.0, static_cast<double>(activeSr) * kCrossfadeDurationSec);
        double minLimiterGain = 1.0;
        constexpr double kInvInt32FullScale = 1.0 / 2147483648.0;
        constexpr double kInt32FullScale = 2147483648.0;
        const bool tasrStereo = tasrEffective && chCount == 2;

        for (size_t f = 0; f < params.frames; ++f) {
            if (volDelta != 0.0) {
                curVol += volDelta;
                if ((volDelta > 0.0 && curVol >= tgtVol) ||
                    (volDelta < 0.0 && curVol <= tgtVol)) {
                    curVol = tgtVol;
                    volDelta = 0.0;
                }
            }
            const double frameVol = std::max(0.0, std::min(1.0, curVol));
            const size_t baseS = f * static_cast<size_t>(params.channels);

            // TASR runs before PEQ on normalized stereo samples [-1, 1].
            double tasrL = 0.0;
            double tasrR = 0.0;
            if (tasrStereo) {
                tasrL = static_cast<double>(params.src[baseS]) * kInvInt32FullScale;
                tasrR = static_cast<double>(params.src[baseS + 1]) * kInvInt32FullScale;
                tasrProcessor.processBlock(&tasrL, &tasrR, 1);
                tasrL *= kInt32FullScale;
                tasrR *= kInt32FullScale;
            }

            double dryScaled[kMaxPeqChannels];
            double wetSamples[kMaxPeqChannels];
            bool frameIsSilent = true;

            for (uint32_t ch = 0; ch < chCount; ++ch) {
                const int32_t rawIn = params.src[baseS + ch];
                if (rawIn != 0) frameIsSilent = false;

                const double dryRaw = static_cast<double>(rawIn);
                const double dryVolScaled = dryRaw * frameVol;
                dryScaled[ch] = dryVolScaled;
                if (std::abs(dryVolScaled) >= 1.0) frameIsSilent = false;

                double x = tasrStereo ? ((ch == 0U) ? tasrL : tasrR) : dryRaw;
                if (peqEffective) {
                    x *= peqBank.preampLinear;
                    for (int b = 0; b < kNumPeqBands; ++b) {
                        const BiquadCoeffs &c = peqBank.bands[b];
                        if (!c.isIdentity) {
                            BiquadState &st = peqFilterStates[ch][b];
                            const double y = c.b0 * x + st.z1;
                            st.z1 = c.b1 * x - c.a1 * y + st.z2;
                            st.z2 = c.b2 * x - c.a2 * y;
                            x = y;
                        }
                    }
                }
                wetSamples[ch] = x;
            }

            if (hypeEffective && chCount == 2) {
                // HypeProcessor64 works on normalized full-scale [-1, 1] samples.
                double hl = wetSamples[0] * kInvInt32FullScale;
                double hr = wetSamples[1] * kInvInt32FullScale;
                hypeProcessor.processBlock(&hl, &hr, 1);
                wetSamples[0] = hl * kInt32FullScale;
                wetSamples[1] = hr * kInt32FullScale;
            }

            if (harmonicsEffective && chCount == 2) {
                constexpr double kInvInt32FullScale = 1.0 / 2147483648.0;
                constexpr double kInt32FullScale = 2147483648.0;
                double hl = wetSamples[0] * kInvInt32FullScale;
                double hr = wetSamples[1] * kInvInt32FullScale;
                harmonicsProcessor.processBlock(&hl, &hr, 1);
                wetSamples[0] = hl * kInt32FullScale;
                wetSamples[1] = hr * kInt32FullScale;
            }

            if (basslaneEffective && chCount == 2) {
                constexpr double kInvInt32FullScale = 1.0 / 2147483648.0;
                constexpr double kInt32FullScale = 2147483648.0;
                double bl = wetSamples[0] * kInvInt32FullScale;
                double br = wetSamples[1] * kInvInt32FullScale;
                basslaneProcessor.processBlock(&bl, &br, 1);
                wetSamples[0] = bl * kInt32FullScale;
                wetSamples[1] = br * kInt32FullScale;
            }

            if (compEffective) {
                compressor.processFrame(wetSamples, chCount, compBank);
            } else if (compressor.isBypassRamping()) {
                compressor.processBypassRampFrame(wetSamples, chCount);
            }

            for (uint32_t ch = 0; ch < chCount; ++ch) {
                const double wetVolScaled = wetSamples[ch] * frameVol;
                if (std::abs(wetVolScaled) >= 1.0) frameIsSilent = false;
                wetSamples[ch] = wetVolScaled;
            }

            if (limiterEnabled) {
                limiter.processFrame(wetSamples, chCount);
                const double lg = limiter.getCurrentGain();
                if (lg < minLimiterGain) {
                    minLimiterGain = lg;
                }
                for (uint32_t ch = 0; ch < chCount; ++ch) {
                    if (std::abs(wetSamples[ch]) >= 1.0) frameIsSilent = false;
                }
            }

            double frameWetMix = 1.0;
            if (anyModuleActive) {
                if (limiterPrefillRemaining > 0) {
                    limiterPrefillRemaining--;
                    frameWetMix = 0.0;
                    wetMix = 0.0;
                } else if (wetMix < 1.0) {
                    wetMix = std::min(1.0, wetMix + crossfadeStep);
                    frameWetMix = wetMix;
                } else {
                    frameWetMix = 1.0;
                }
            } else if (wetMix > 0.0 || limiterPrefillRemaining > 0) {
                limiterPrefillRemaining = 0;
                wetMix = std::max(0.0, wetMix - crossfadeStep);
                frameWetMix = wetMix;
            } else {
                frameWetMix = 0.0;
            }

            double finalSamples[kMaxPeqChannels];
            if (frameWetMix >= 1.0) {
                for (uint32_t ch = 0; ch < chCount; ++ch) {
                    finalSamples[ch] = wetSamples[ch];
                }
            } else if (frameWetMix <= 0.0) {
                for (uint32_t ch = 0; ch < chCount; ++ch) {
                    finalSamples[ch] = dryScaled[ch];
                }
            } else {
                const double dryMix = 1.0 - frameWetMix;
                for (uint32_t ch = 0; ch < chCount; ++ch) {
                    finalSamples[ch] = dryScaled[ch] * dryMix + wetSamples[ch] * frameWetMix;
                }
            }

            if (frameIsSilent) {
                if (consecutiveSilentFrames < kSilenceGateFrames) {
                    consecutiveSilentFrames++;
                }
            } else {
                consecutiveSilentFrames = 0;
            }
            const bool applyDither =
                (consecutiveSilentFrames < kSilenceGateFrames) &&
                (anyModuleActive || compRampActive || (frameWetMix > 0.0) || (frameVol < 0.9999 && frameVol > 0.00001));

            PcmPacker::packDitheredFrame(params, baseS, chCount, need24QuantIn32, applyDither, finalSamples, dither);
        }

        outResult.finalVolume = curVol;
        outResult.compressorGainDb = (compEffective || compressor.isBypassRamping())
            ? compressor.getLastAppliedGainDb()
            : 0.0f;
        outResult.limiterGainReductionDb = (minLimiterGain < 0.9999)
            ? static_cast<float>(20.0 * std::log10(minLimiterGain))
            : 0.0f;
        outResult.peqEffective = peqEffective;
        outResult.compEffective = compEffective;
    }

private:
    DynamicsCompressor compressor;
    StereoLinkedPeakLimiter limiter;
    MultiChannelTpdfDither dither;
    uint32_t consecutiveSilentFrames = 0;
    double wetMix = 0.0;
    int limiterPrefillRemaining = 0;
    bool prevAnyModuleActive = false;
    bool prevCompEffective = false;
};

#endif // TSROSSA_DSP_PIPELINE_H

#include <jni.h>

#include "AudioEngineState.h"

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_setPeqEnabled(JNIEnv *env, jobject thiz, jboolean enabled) {
    const bool enableBool = (enabled == JNI_TRUE);
    const bool wasEnabled = g_audioState.peqState.enabled.load(std::memory_order_relaxed);
    if (enableBool) {
        uint32_t sr = g_audioState.sampleRate.load(std::memory_order_relaxed);
        if (sr > 0) {
            g_audioState.peqState.updateCoefficients(sr);
        }
        if (!wasEnabled) {
            g_audioState.peqState.requestStateReset();
        }
    }
    g_audioState.peqState.enabled.store(enableBool, std::memory_order_release);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_isPeqEnabled(JNIEnv *env, jobject thiz) {
    return g_audioState.peqState.enabled.load(std::memory_order_relaxed) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_setPeqPreampDb(JNIEnv *env, jobject thiz, jfloat preampDb) {
    g_audioState.peqState.preampDb.store(preampDb, std::memory_order_release);
    uint32_t sr = g_audioState.sampleRate.load(std::memory_order_relaxed);
    if (sr > 0) {
        g_audioState.peqState.updateCoefficients(sr);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_setPeqBand(
    JNIEnv *env, jobject thiz,
    jint bandIndex, jfloat freqHz, jfloat gainDb, jfloat q, jint filterType, jboolean enabled) {
    uint32_t sr = g_audioState.sampleRate.load(std::memory_order_relaxed);
    g_audioState.peqState.setSingleBand(
        static_cast<int>(bandIndex),
        freqHz,
        gainDb,
        q,
        static_cast<int>(filterType),
        enabled == JNI_TRUE,
        sr
    );
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_setPeqAllBands(
    JNIEnv *env, jobject thiz,
    jfloatArray freqs, jfloatArray gains, jfloatArray qs, jintArray filterTypes) {
    if (!freqs || !gains || !qs || !filterTypes) return;
    jsize len = env->GetArrayLength(freqs);
    if (len > kNumPeqBands) len = kNumPeqBands;

    jfloat *fBuf = env->GetFloatArrayElements(freqs, nullptr);
    jfloat *gBuf = env->GetFloatArrayElements(gains, nullptr);
    jfloat *qBuf = env->GetFloatArrayElements(qs, nullptr);
    jint *tBuf = env->GetIntArrayElements(filterTypes, nullptr);

    uint32_t sr = g_audioState.sampleRate.load(std::memory_order_relaxed);
    g_audioState.peqState.setAllBands(fBuf, gBuf, qBuf, tBuf, len, sr);

    env->ReleaseFloatArrayElements(freqs, fBuf, JNI_ABORT);
    env->ReleaseFloatArrayElements(gains, gBuf, JNI_ABORT);
    env->ReleaseFloatArrayElements(qs, qBuf, JNI_ABORT);
    env->ReleaseIntArrayElements(filterTypes, tBuf, JNI_ABORT);
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_setPeqFullConfig(
    JNIEnv *env, jobject thiz,
    jboolean enabled, jfloat preampDb,
    jfloatArray freqs, jfloatArray gains, jfloatArray qs, jintArray filterTypes) {
    if (!freqs || !gains || !qs || !filterTypes) return;
    jsize len = env->GetArrayLength(freqs);
    if (len > kNumPeqBands) len = kNumPeqBands;

    jfloat *fBuf = env->GetFloatArrayElements(freqs, nullptr);
    jfloat *gBuf = env->GetFloatArrayElements(gains, nullptr);
    jfloat *qBuf = env->GetFloatArrayElements(qs, nullptr);
    jint *tBuf = env->GetIntArrayElements(filterTypes, nullptr);

    uint32_t sr = g_audioState.sampleRate.load(std::memory_order_relaxed);
    g_audioState.peqState.setFullConfig(
        enabled == JNI_TRUE,
        preampDb,
        fBuf,
        gBuf,
        qBuf,
        tBuf,
        len,
        sr
    );

    env->ReleaseFloatArrayElements(freqs, fBuf, JNI_ABORT);
    env->ReleaseFloatArrayElements(gains, gBuf, JNI_ABORT);
    env->ReleaseFloatArrayElements(qs, qBuf, JNI_ABORT);
    env->ReleaseIntArrayElements(filterTypes, tBuf, JNI_ABORT);
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_resetPeqState(JNIEnv *env, jobject thiz) {
    g_audioState.peqState.requestStateReset();
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_setCompressorFullConfig(
    JNIEnv *env, jobject thiz,
    jboolean enabled,
    jfloat downThresholdDb,
    jfloat downRatio,
    jfloat upThresholdDb,
    jfloat upRatio,
    jfloat maxUpwardBoostDb,
    jfloat floorThresholdDb,
    jfloat kneeDb,
    jfloat attackMs,
    jfloat releaseMs,
    jfloat makeupGainDb,
    jfloat sidechainHpfHz,
    jboolean useRmsDetector
) {
    uint32_t sr = g_audioState.sampleRate.load(std::memory_order_relaxed);
    g_audioState.compressorState.setFullConfig(
        enabled == JNI_TRUE,
        downThresholdDb,
        downRatio,
        upThresholdDb,
        upRatio,
        maxUpwardBoostDb,
        floorThresholdDb,
        kneeDb,
        attackMs,
        releaseMs,
        makeupGainDb,
        sidechainHpfHz,
        useRmsDetector == JNI_TRUE,
        sr
    );
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_isCompressorEnabled(JNIEnv *env, jobject thiz) {
    return g_audioState.compressorState.enabled.load(std::memory_order_relaxed) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_resetCompressorState(JNIEnv *env, jobject thiz) {
    g_audioState.compressorState.requestStateReset();
    g_audioState.lastCompressorGainDb.store(0.0f, std::memory_order_relaxed);
}

extern "C" JNIEXPORT jfloat JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_getCompressorGainDb(JNIEnv *env, jobject thiz) {
    return static_cast<jfloat>(g_audioState.lastCompressorGainDb.load(std::memory_order_relaxed));
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_setHypeEnabled(JNIEnv *env, jobject thiz, jboolean enabled) {
    const bool en = (enabled == JNI_TRUE);
    if (en) {
        uint32_t sr = g_audioState.sampleRate.load(std::memory_order_relaxed);
        if (sr > 0) {
            g_audioState.dspPipeline.hypeProcessor.prepare(sr, 4096);
        }
    }
    g_audioState.hypeEnabled.store(en, std::memory_order_release);
    g_audioState.dspPipeline.hypeProcessor.enabled.store(en, std::memory_order_release);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_isHypeEnabled(JNIEnv *env, jobject thiz) {
    return g_audioState.hypeEnabled.load(std::memory_order_relaxed) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_setHypeGlobal(
    JNIEnv *env, jobject thiz,
    jdouble mix, jdouble target, jdouble tone, jboolean autoGain, jint clipper,
    jdouble fc1, jdouble fc2) {
    g_audioState.dspPipeline.hypeProcessor.hypeMix.store(mix, std::memory_order_release);
    g_audioState.dspPipeline.hypeProcessor.targetDb.store(target, std::memory_order_release);
    g_audioState.dspPipeline.hypeProcessor.tone.store(tone, std::memory_order_release);
    g_audioState.dspPipeline.hypeProcessor.autoGainEnabled.store(autoGain == JNI_TRUE, std::memory_order_release);
    g_audioState.dspPipeline.hypeProcessor.finalClipperMode.store(clipper, std::memory_order_release);
    g_audioState.dspPipeline.hypeProcessor.fc1.store(fc1, std::memory_order_release);
    g_audioState.dspPipeline.hypeProcessor.fc2.store(fc2, std::memory_order_release);
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_setHypeBand(
    JNIEnv *env, jobject thiz,
    jint band, jint compMode, jdouble body, jdouble transient, jdouble maxGain,
    jdouble gateThreshold, jboolean parallelGate, jint harmMode,
    jdouble drive, jdouble intensity, jdouble widthDry, jdouble widthWet) {
    if (band < 0 || band >= 3) return;
    auto &hp = g_audioState.dspPipeline.hypeProcessor;
    hp.compMode[band].store(compMode, std::memory_order_release);
    hp.body[band].store(body, std::memory_order_release);
    hp.transient[band].store(transient, std::memory_order_release);
    hp.maxGain[band].store(maxGain, std::memory_order_release);
    hp.gateThreshold[band].store(gateThreshold, std::memory_order_release);
    hp.parallelGate[band].store(parallelGate == JNI_TRUE, std::memory_order_release);
    hp.harmMode[band].store(harmMode, std::memory_order_release);
    hp.drive[band].store(drive, std::memory_order_release);
    hp.intensity[band].store(intensity, std::memory_order_release);
    hp.widthDry[band].store(widthDry, std::memory_order_release);
    hp.widthWet[band].store(widthWet, std::memory_order_release);
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_getHypeMeters(JNIEnv *env, jobject thiz, jdoubleArray outMeters) {
    if (!outMeters) return;
    if (env->GetArrayLength(outMeters) < 10) return;
    auto &hp = g_audioState.dspPipeline.hypeProcessor;
    jdouble buf[10];
    for (int b = 0; b < 3; ++b) {
        buf[b] = hp.gainReductionDb[b].load(std::memory_order_relaxed);
        buf[3 + b] = hp.thdPercent[b].load(std::memory_order_relaxed);
    }
    buf[6] = hp.autoGainDb.load(std::memory_order_relaxed);
    buf[7] = hp.gainReductionDb[0].load(std::memory_order_relaxed);
    buf[8] = hp.gainReductionDb[1].load(std::memory_order_relaxed);
    buf[9] = hp.gainReductionDb[2].load(std::memory_order_relaxed);
    env->SetDoubleArrayRegion(outMeters, 0, 10, buf);
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_nativeSetHarmonicsEnabled(
    JNIEnv *env, jobject thiz, jboolean enabled) {
    const bool en = (enabled == JNI_TRUE);
    auto &hp = g_audioState.dspPipeline.harmonicsProcessor;
    if (en) {
        uint32_t sr = g_audioState.sampleRate.load(std::memory_order_relaxed);
        if (sr > 0) {
            hp.prepare(static_cast<double>(sr), 4096);
        }
    }
    g_audioState.harmonicsEnabled.store(en, std::memory_order_release);
    hp.enabled.store(en, std::memory_order_release);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_isHarmonicsEnabled(JNIEnv *env, jobject thiz) {
    return g_audioState.harmonicsEnabled.load(std::memory_order_relaxed) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_nativeSetHarmonicsParams(
    JNIEnv *env, jobject thiz,
    jint driveType,
    jdouble inputGainDb,
    jdouble drive,
    jdouble character,
    jboolean dynamicsEnabled,
    jdouble dynamics,
    jint filterPosition,
    jdouble lowCutHz,
    jint lowCutPoles,
    jdouble highCutHz,
    jint highCutPoles,
    jdouble dryWet,
    jdouble outputGainDb,
    jboolean autoGain) {
    HarmonicsParams p;
    p.driveType = static_cast<int>(driveType);
    p.inputGainDb = static_cast<double>(inputGainDb);
    p.drive = static_cast<double>(drive);
    p.character = static_cast<double>(character);
    p.dynamicsEnabled = (dynamicsEnabled == JNI_TRUE);
    p.dynamics = static_cast<double>(dynamics);
    p.filterPosition = static_cast<int>(filterPosition);
    p.lowCutHz = static_cast<double>(lowCutHz);
    p.lowCutPoles = static_cast<int>(lowCutPoles);
    p.highCutHz = static_cast<double>(highCutHz);
    p.highCutPoles = static_cast<int>(highCutPoles);
    p.dryWet = static_cast<double>(dryWet);
    p.outputGainDb = static_cast<double>(outputGainDb);
    p.autoGainCompensation = (autoGain == JNI_TRUE);
    g_audioState.dspPipeline.harmonicsProcessor.applyParams(p);
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_nativeGetHarmonicsMeters(
    JNIEnv *env, jobject thiz, jdoubleArray outMeters) {
    if (!outMeters) return;
    const jsize len = env->GetArrayLength(outMeters);
    if (len < 7) return;
    auto &ht = g_audioState.dspPipeline.harmonicsProcessor.telemetry;
    jdouble buf[8];
    buf[0] = ht.inputVuDbL.load(std::memory_order_relaxed);
    buf[1] = ht.inputVuDbR.load(std::memory_order_relaxed);
    buf[2] = ht.outputPeakDbL.load(std::memory_order_relaxed);
    buf[3] = ht.outputPeakDbR.load(std::memory_order_relaxed);
    buf[4] = ht.thdPercentL.load(std::memory_order_relaxed);
    buf[5] = ht.thdPercentR.load(std::memory_order_relaxed);
    buf[6] = ht.dtcGainDb.load(std::memory_order_relaxed);
    buf[7] = ht.outputPeakDb.load(std::memory_order_relaxed);
    const jsize count = len >= 8 ? 8 : 7;
    env->SetDoubleArrayRegion(outMeters, 0, count, buf);
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_nativeSetTasrEnabled(JNIEnv *env, jobject thiz, jboolean enabled) {
    const bool en = (enabled == JNI_TRUE);
    auto &tp = g_audioState.dspPipeline.tasrProcessor;
    if (en) {
        uint32_t sr = g_audioState.sampleRate.load(std::memory_order_relaxed);
        if (sr > 0) {
            tp.prepare(static_cast<double>(sr), 4096);
        }
    }
    g_audioState.tasrEnabled.store(en, std::memory_order_release);
    tp.enabled.store(en, std::memory_order_release);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_isTasrEnabled(JNIEnv *env, jobject thiz) {
    return g_audioState.tasrEnabled.load(std::memory_order_relaxed) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_nativeSetTasrParams(
    JNIEnv *env, jobject thiz,
    jdouble amount,
    jdouble gmaxDb,
    jdouble attackMs,
    jdouble releaseMs,
    jdouble toneLowsDb,
    jdouble toneLoMidsDb,
    jdouble toneHiMidsDb,
    jdouble toneHighsDb) {
    TasrParams p;
    p.enabled = g_audioState.tasrEnabled.load(std::memory_order_relaxed);
    p.amount = static_cast<double>(amount);
    p.gmaxDb = static_cast<double>(gmaxDb);
    p.attackMs = static_cast<double>(attackMs);
    p.releaseMs = static_cast<double>(releaseMs);
    p.toneLowsDb = static_cast<double>(toneLowsDb);
    p.toneLoMidsDb = static_cast<double>(toneLoMidsDb);
    p.toneHiMidsDb = static_cast<double>(toneHiMidsDb);
    p.toneHighsDb = static_cast<double>(toneHighsDb);
    g_audioState.dspPipeline.tasrProcessor.applyParams(p);
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_nativeSetBasslaneEnabled(JNIEnv *env, jobject thiz, jboolean enabled) {
    const bool en = (enabled == JNI_TRUE);
    auto &bp = g_audioState.dspPipeline.basslaneProcessor;
    if (en) {
        uint32_t sr = g_audioState.sampleRate.load(std::memory_order_relaxed);
        if (sr > 0) {
            bp.prepare(static_cast<double>(sr), 4096);
        }
    }
    g_audioState.basslaneEnabled.store(en, std::memory_order_release);
    bp.enabled.store(en, std::memory_order_release);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_isBasslaneEnabled(JNIEnv *env, jobject thiz) {
    return g_audioState.basslaneEnabled.load(std::memory_order_relaxed) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_nativeSetBasslaneParams(
    JNIEnv *env, jobject thiz,
    jboolean linearPhase,
    jboolean subFilterEnabled, jdouble subFreqHz, jint subMode, jint subSlope, jdouble subBoostAmount, jboolean subPost,
    jint filterType, jdouble freqHz, jint lpSlope, jint bpWidthMode,
    jint monoMode, jdouble recAmount, jdouble recSpeedMs, jdouble recDelayMs,
    jint harmSource, jint harmType, jdouble harmAmount, jdouble harmMidSide, jdouble harmDampen, jdouble harmCompress, jdouble harmLevel,
    jdouble width,
    jint dynMode, jdouble dynThreshDb, jdouble dynReleaseMs, jdouble dynAmount,
    jdouble bandGainDb, jdouble inputGainDb, jdouble outputGainDb,
    jboolean limiterEnabled, jdouble limitThresholdDb,
    jint monitorMode) {
    auto &bp = g_audioState.dspPipeline.basslaneProcessor;
    bp.linearPhase.store(linearPhase == JNI_TRUE, std::memory_order_release);
    bp.subFilterEnabled.store(subFilterEnabled == JNI_TRUE, std::memory_order_release);
    bp.subFreqHz.store(subFreqHz, std::memory_order_release);
    bp.subMode.store(subMode, std::memory_order_release);
    bp.subSlope.store(subSlope, std::memory_order_release);
    bp.subBoostAmount.store(subBoostAmount, std::memory_order_release);
    bp.subPost.store(subPost == JNI_TRUE, std::memory_order_release);
    bp.filterType.store(filterType, std::memory_order_release);
    bp.freqHz.store(freqHz, std::memory_order_release);
    bp.lpSlope.store(lpSlope, std::memory_order_release);
    bp.bpWidthMode.store(bpWidthMode, std::memory_order_release);
    bp.monoMode.store(monoMode, std::memory_order_release);
    bp.recAmount.store(recAmount, std::memory_order_release);
    bp.recSpeedMs.store(recSpeedMs, std::memory_order_release);
    bp.recDelayMs.store(recDelayMs, std::memory_order_release);
    bp.harmSource.store(harmSource, std::memory_order_release);
    bp.harmType.store(harmType, std::memory_order_release);
    bp.harmAmount.store(harmAmount, std::memory_order_release);
    bp.harmMidSide.store(harmMidSide, std::memory_order_release);
    bp.harmDampen.store(harmDampen, std::memory_order_release);
    bp.harmCompress.store(harmCompress, std::memory_order_release);
    bp.harmLevel.store(harmLevel, std::memory_order_release);
    bp.width.store(width, std::memory_order_release);
    bp.dynMode.store(dynMode, std::memory_order_release);
    bp.dynThreshDb.store(dynThreshDb, std::memory_order_release);
    bp.dynReleaseMs.store(dynReleaseMs, std::memory_order_release);
    bp.dynAmount.store(dynAmount, std::memory_order_release);
    bp.bandGainDb.store(bandGainDb, std::memory_order_release);
    bp.inputGainDb.store(inputGainDb, std::memory_order_release);
    bp.outputGainDb.store(outputGainDb, std::memory_order_release);
    bp.limiterEnabled.store(limiterEnabled == JNI_TRUE, std::memory_order_release);
    bp.limitThresholdDb.store(limitThresholdDb, std::memory_order_release);
    bp.monitorMode.store(monitorMode, std::memory_order_release);
}

extern "C" JNIEXPORT void JNICALL
Java_com_yuka_musicplayer_audio_AudioEngine_nativeGetBasslaneTelemetry(JNIEnv *env, jobject thiz, jdoubleArray outMeters) {
    if (!outMeters) return;
    if (env->GetArrayLength(outMeters) < 17) return;
    auto &t = g_audioState.dspPipeline.basslaneProcessor.telemetry;
    jdouble buf[17];
    for (int i = 0; i < 5; ++i) {
        buf[i] = t.bandLevel[i].load(std::memory_order_relaxed);
        buf[5 + i] = t.bandBalance[i].load(std::memory_order_relaxed);
        buf[10 + i] = t.bandCorr[i].load(std::memory_order_relaxed);
    }
    buf[15] = t.limiterGrDb.load(std::memory_order_relaxed);
    buf[16] = t.dynGrDb.load(std::memory_order_relaxed);
    env->SetDoubleArrayRegion(outMeters, 0, 17, buf);
}
